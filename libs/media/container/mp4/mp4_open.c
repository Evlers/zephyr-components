/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Classic MP4 header parsing and metadata page cache.
 */

#include "mp4_priv.h"

/* MP4D_open calls these hooks synchronously. All storage belongs to its token. */
static void *mp4d_alloc(void *token, uint64_t bytes)
{
	struct session *s = token;
	if (!bytes || bytes > sizeof(s->configs) - s->used) {
		s->error = -ENOSPC;
		return NULL;
	}
	s->used += bytes;
	return s->configs + s->used - bytes;
}

static void *mp4d_tracks(void *token, unsigned int count)
{
	struct session *s = token;
	if (count > MP4_MAX_TRACKS) {
		s->error = -E2BIG;
		return NULL;
	}
	return s->raw;
}

/* The upstream implementation defines the box identifiers used below. */
static int mp4d_box(void *token, unsigned int id, uint32_t *name, uint32_t flags, uint64_t pos,
		    uint64_t len, unsigned int depth);

#define MP4D_PAGED
#define MP4D_64BIT_SUPPORTED 1
#define MINIMP4_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#include "minimp4.h"
#pragma GCC diagnostic pop

int mp4_cached_read(struct session *s, uint64_t pos, void *dst, size_t len)
{
	uint8_t *out = dst;
	if (pos > s->size || len > s->size - pos) {
		return -EBADMSG;
	}
	while (len) {
		unsigned int skip = pos % MP4_PAGE_BYTES;
		uint64_t base = pos - skip;
		struct page *p = &s->pages[0];
		for (unsigned int i = 0; i < MP4_PAGES; ++i) {
			struct page *q = &s->pages[i];
			if (q->age && q->offset == base) {
				p = q;
				break;
			}
			if (q->age < p->age) {
				p = q;
			}
		}
		if (!p->age || p->offset != base) {
			size_t bytes =
				s->size - base < MP4_PAGE_BYTES ? s->size - base : MP4_PAGE_BYTES;
			p->age = 0;
			int rc = s->read_at(s->ctx, base, p->data, bytes);
			if (rc) {
				return rc < 0 ? rc : -EIO;
			}
			s->reads++;
			p->offset = base;
		}
		p->age = ++s->clock;
		size_t n = MP4_PAGE_BYTES - skip;
		if (n > len) {
			n = len;
		}
		memcpy(out, p->data + skip, n);
		pos += n;
		out += n;
		len -= n;
	}
	return 0;
}

static int header_read(int64_t pos, void *dst, size_t len, void *token)
{
	struct session *s = token;
	if (!s->error) {
		s->error = mp4_cached_read(s, pos, dst, len);
	}
	return s->error;
}

static int record_table(struct session *s, struct index_track *t, uint32_t name, uint32_t flags,
			uint64_t pos, uint64_t len)
{
	struct table *table;
	uint8_t buf[8];
	unsigned int header = 4;
	unsigned int stride = 4;
	switch (name) {
	case BOX_stsz:
		table = &t->sizes;
		header = 8;
		break;
	case BOX_stsc:
		table = &t->mapping;
		stride = 12;
		break;
	case BOX_ctts:
		table = &t->offsets;
		t->signed_offsets = (flags >> 24) == 1;
		stride = 8;
		break;
	case BOX_stts:
		table = &t->times;
		stride = 8;
		break;
	case BOX_stss:
		table = &t->sync;
		break;
	default:
		table = &t->chunks;
		t->wide = name == BOX_co64;
		stride = t->wide ? 8 : 4;
		break;
	}
	if (table->pos || len < header) {
		return -EBADMSG;
	}
	int rc = mp4_cached_read(s, pos, buf, header);
	if (rc) {
		return rc;
	}
	if (name == BOX_stsz) {
		t->fixed_size = be32(buf);
		if (t->fixed_size) {
			stride = 0;
		}
	}
	table->count = be32(buf + header - 4);
	table->pos = pos + header;
	return len - header == (uint64_t)table->count * stride ? 0 : -EBADMSG;
}

/* Support a leading gap followed by exactly one unit-rate media segment. */
static int parse_elst(struct index_track *t, const uint8_t *buf, size_t payload)
{
	uint8_t version = buf[0];
	uint32_t count = be32(buf + 4);
	unsigned int entry_size = version == 1 ? 20U : 12U;

	if (version > 1 || buf[1] || buf[2] || buf[3] ||
	    (uint64_t)count * entry_size != payload - 8U) {
		return -EBADMSG;
	}
	uint64_t empty_ticks = 0;
	const uint8_t *p = buf + 8;

	for (uint32_t i = 0; i < count; i++, p += entry_size) {
		uint64_t segment;
		int64_t media_time;

		if (version == 1) {
			segment = be64(p);
			media_time = (int64_t)be64(p + 8);
		} else {
			segment = be32(p);
			media_time = (int32_t)be32(p + 4);
		}
		uint16_t rate_int = be16(p + (version == 1 ? 16 : 8));
		uint16_t rate_frac = be16(p + (version == 1 ? 18 : 10));

		if (rate_int != 1U || rate_frac != 0U) {
			return -ENOTSUP;
		}
		if (media_time == -1) {
			if (t->has_edit || segment > UINT64_MAX - empty_ticks) {
				return -ENOTSUP;
			}
			empty_ticks += segment;
			continue;
		}
		if (media_time < 0 || t->has_edit) {
			return -ENOTSUP;
		}
		t->has_edit = true;
		t->edit_start_movie = empty_ticks;
		t->edit_media_time = media_time;
		t->edit_duration_movie = segment;
	}
	return t->has_edit ? 0 : -ENOTSUP;
}

static int record_edit_list(struct session *s, struct index_track *t, uint64_t pos, uint64_t len)
{
	uint8_t buf[128];
	uint64_t offset = pos;
	uint64_t end = pos + len;

	while (offset < end) {
		if (end - offset < 8U) {
			return -EBADMSG;
		}
		uint8_t hdr[8];
		int rc = mp4_cached_read(s, offset, hdr, sizeof(hdr));

		if (rc) {
			return rc;
		}
		uint32_t size32 = be32(hdr);
		uint32_t name = be32(hdr + 4);
		uint64_t box_size;
		unsigned int header_size = 8U;

		if (size32 == 1U) {
			uint8_t large[8];

			if (end - offset < 16U) {
				return -EBADMSG;
			}
			rc = mp4_cached_read(s, offset + 8U, large, sizeof(large));
			if (rc) {
				return rc;
			}
			box_size = be64(large);
			header_size = 16U;
			if (box_size < 16U || box_size > end - offset) {
				return -EBADMSG;
			}
		} else if (size32 == 0U) {
			box_size = end - offset;
		} else {
			if (size32 < 8U || (uint64_t)size32 > end - offset) {
				return -EBADMSG;
			}
			box_size = size32;
		}
		if (name != BOX_elst) {
			offset += box_size;
			continue;
		}
		uint64_t payload = box_size - header_size;

		if (t->has_edit || payload < 8U) {
			return -EBADMSG;
		}
		if (payload > sizeof(buf)) {
			return -ENOTSUP;
		}
		rc = mp4_cached_read(s, offset + header_size, buf, (size_t)payload);
		if (rc) {
			return rc;
		}
		rc = parse_elst(t, buf, (size_t)payload);
		if (rc) {
			return rc;
		}
		offset += box_size;
	}
	return t->has_edit ? 0 : -EBADMSG;
}

static int mp4d_box(void *token, unsigned int id, uint32_t *name, uint32_t flags, uint64_t pos,
		    uint64_t len, unsigned int depth)
{
	struct session *s = token;
	uint8_t buf[4];

	if (s->error) {
		return s->error;
	}
	if (pos > s->size || len > s->size - pos) {
		return -EBADMSG;
	}
	switch (*name) {
	case BOX_moof:
	case BOX_mvex:
	case BOX_stz2:
	case FOUR_CHAR_INT('e', 'n', 'c', 'v'):
	case FOUR_CHAR_INT('e', 'n', 'c', 'a'):
		s->error = -ENOTSUP;
		break;
	case BOX_mdat:
		if (depth || s->media_count == MP4_MEDIA_RANGES) {
			return -ENOTSUP;
		}
		s->media[s->media_count].start = pos;
		s->media[s->media_count++].end = pos + len;
		break;
	case BOX_udta:
		/* Skip optional tags and album art, which can dwarf the codec headers. */
		*name = 0;
		break;
	case BOX_edts:
		if (id >= MP4_MAX_TRACKS || depth != 2 || s->tracks[id].has_edit) {
			return -EBADMSG;
		}
		/* minimp4 reports only success/failure. Preserve the callback errno. */
		s->error = record_edit_list(s, &s->tracks[id], pos, len);
		break;
	case BOX_stsd:
		if (id >= MP4_MAX_TRACKS || len < 4 || header_read(pos, buf, 4, s)) {
			return -EBADMSG;
		}
		if (be32(buf) != 1) {
			s->error = -ENOTSUP;
		}
		break;
	case BOX_stts:
	case BOX_ctts:
	case BOX_stsc:
	case BOX_stss:
	case BOX_co64:
	case BOX_stco:
	case BOX_stsz:
		if (id >= MP4_MAX_TRACKS || depth < 5) {
			return -EBADMSG;
		}
		s->error = record_table(s, &s->tracks[id], *name, flags, pos, len);
		*name = 0;
		break;
	default:
		break;
	}
	return s->error;
}

static int describe(struct session *s, MP4D_demux_t *d, unsigned int id)
{
	struct index_track *t = &s->tracks[id];
	struct mp4_track *info = &t->info;
	const MP4D_track_t *raw = &s->raw[id];

	info->samples = t->sizes.count;
	info->timescale = raw->timescale;
	info->duration = ((uint64_t)raw->duration_hi << 32) | raw->duration_lo;
	info->movie_timescale = s->movie_timescale ? s->movie_timescale : info->timescale;
	if (t->has_edit) {
		info->edit_start = t->edit_start_movie;
		info->edit_media_time = t->edit_media_time;
		info->edit_duration = t->edit_duration_movie;
	}
	if (!info->timescale || !info->samples || !t->times.count || !t->mapping.count ||
	    !t->chunks.count || t->chunks.count > info->samples ||
	    t->mapping.count > t->chunks.count || t->sync.count > info->samples) {
		return -EBADMSG;
	}
	if (raw->sample_entry == BOX_avc1 && raw->handler_type == MP4D_HANDLER_TYPE_VIDE) {
		int n = 0;
		info->codec = MP4_AVC;
		info->width = raw->SampleDescription.video.width;
		info->height = raw->SampleDescription.video.height;
		info->nal_length_bytes = 1 + raw->CodecDescription.avc1.lengthSizeMinusOne;
		info->sps = MP4D_read_sps(d, id, 0, &n);
		info->sps_size = n;
		info->pps = MP4D_read_pps(d, id, 0, &n);
		info->pps_size = n;
		if (!info->sps || !info->pps || !info->sps_size || !info->pps_size ||
		    raw->CodecDescription.avc1.configurationVersion != 1 ||
		    info->nal_length_bytes == 3) {
			return -EBADMSG;
		}
		if (MP4D_read_sps(d, id, 1, &n) || MP4D_read_pps(d, id, 1, &n)) {
			return -ENOTSUP;
		}
	} else if (raw->sample_entry == BOX_mp4a && raw->handler_type == MP4D_HANDLER_TYPE_SOUN &&
		   raw->object_type_indication == MP4_OBJECT_TYPE_AUDIO_ISO_IEC_14496_3 &&
		   raw->dsi_bytes >= 2 && (raw->dsi[0] >> 3) >= 1 && (raw->dsi[0] >> 3) <= 5) {
		info->codec = MP4_AAC;
		info->sample_rate = raw->SampleDescription.audio.samplerate_hz;
		info->channels = raw->SampleDescription.audio.channelcount;
		info->audio_config = raw->dsi;
		info->audio_config_size = raw->dsi_bytes;
	}
	return 0;
}

int mp4_open(union mp4_workspace *work, mp4_read_at_t read_at, void *ctx, uint64_t size)
{
	struct session *s = (void *)work;
	MP4D_demux_t d;
	if (!work) {
		return -EINVAL;
	}
	memset(s, 0, sizeof(*s));
	if (!read_at || size < 8 || size > INT64_MAX) {
		return -EINVAL;
	}
	s->read_at = read_at;
	s->ctx = ctx;
	s->size = size;
	if (!MP4D_open(&d, header_read, s, size) || s->error || !s->media_count) {
		return s->error ? s->error : -EBADMSG;
	}
	s->movie_timescale = d.timescale;
	for (unsigned int i = 0; i < d.track_count; ++i) {
		int rc = describe(s, &d, i);
		if (rc) {
			return rc;
		}
	}
	s->count = d.track_count;
	return s->count;
}

const struct mp4_track *mp4_track_get(const union mp4_workspace *work, unsigned int id)
{
	const struct session *s = (const void *)work;
	return s && id < s->count ? &s->tracks[id].info : NULL;
}

uint32_t mp4_page_reads(const union mp4_workspace *work)
{
	const struct session *s = (const void *)work;
	return s ? s->reads : 0;
}
