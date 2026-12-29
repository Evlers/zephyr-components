/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/sys/util.h>
#if defined(CONFIG_AUDIO_READER_VORBIS)
#include <tremor/ivorbisfile.h>
#endif
#if defined(CONFIG_AUDIO_READER_OPUS)
#include <opusfile.h>
#endif

#include "reader.h"

struct ogg_file {
	struct audio_reader base;
	uint64_t offset;
	enum audio_reader_format codec;
	union {
#if defined(CONFIG_AUDIO_READER_VORBIS)
		OggVorbis_File vorbis;
#endif
#if defined(CONFIG_AUDIO_READER_OPUS)
		OggOpusFile *opus;
#endif
	};
	uint64_t remaining;
};

/* A page contains a fixed header, up to 255 lacing values and their payload. */
#define MAX_PAGE_BYTES (27U + 255U + 255U * 255U)

static int identify(const ogg_page *page, enum audio_reader_format *format)
{
	if (!ogg_page_bos(page) || ogg_page_continued(page) || ogg_page_packets(page) != 1) {
		return -EBADMSG;
	}
	if (page->body_len >= 8 && !memcmp(page->body, "OpusHead", 8)) {
		*format = AUDIO_READER_OPUS;
	} else if (page->body_len >= 7 && !memcmp(page->body, "\x01vorbis", 7)) {
		*format = AUDIO_READER_VORBIS;
	} else {
		return -ENOTSUP;
	}
	return 0;
}

/* The file APIs can report normal EOF on a truncated stream. Require an
 * intact EOS page ending exactly at the file boundary before trusting totals.
 */
static int check_page(struct audio_input *in, size_t window, enum audio_reader_format *format)
{
	ogg_sync_state sync;
	ogg_page page;
	size_t size = MIN(in->size, window);
	uint64_t offset = format ? 0 : in->size - size;
	int rc;

	ogg_sync_init(&sync);
	char *data = ogg_sync_buffer(&sync, size);

	if (!data) {
		rc = -ENOMEM;
		goto out;
	}
	rc = reader_read_at(in, offset, data, size);
	if (rc) {
		goto out;
	}
	ogg_sync_wrote(&sync, size);
	rc = -EBADMSG;
	if (format) {
		if (ogg_sync_pageout(&sync, &page) == 1) {
			rc = identify(&page, format);
		}
	} else {
		int result;

		/* The tail window may begin in the middle of a packet. */
		while ((result = ogg_sync_pageout(&sync, &page)) != 0) {
			if (result > 0 && ogg_page_eos(&page) &&
			    page.body + page.body_len == (unsigned char *)data + size) {
				rc = 0;
				break;
			}
		}
	}
out:
	ogg_sync_clear(&sync);
	return rc;
}

int reader_ogg_probe(struct audio_input *in, enum audio_reader_format *format)
{
	/* Both codecs require their identification packet on its own page. */
	int rc = check_page(in, 4096, format);

	if (!rc) {
		rc = check_page(in, 4096, NULL);
		if (rc == -EBADMSG && in->size > 4096) {
			rc = check_page(in, MAX_PAGE_BYTES, NULL);
		}
	}
	return rc;
}

static int read_bytes(struct ogg_file *stream, void *dst, size_t bytes)
{
	if (reader_read_at(&stream->base.input, stream->offset, dst, bytes)) {
		return -1;
	}
	stream->offset += bytes;
	return (int)bytes;
}

static int seek_bytes(struct ogg_file *stream, int64_t delta, int whence)
{
	int64_t size = stream->base.input.size;
	int64_t base;

	switch (whence) {
	case SEEK_SET:
		base = 0;
		break;
	case SEEK_CUR:
		base = stream->offset;
		break;
	case SEEK_END:
		base = size;
		break;
	default:
		return -1;
	}
	if (delta < -base || delta > size - base || stream->base.input.error) {
		return -1;
	}
	stream->offset = base + delta;
	return 0;
}

#if defined(CONFIG_AUDIO_READER_VORBIS)
static size_t vorbis_read(void *dst, size_t size, size_t count, void *ctx)
{
	struct ogg_file *stream = ctx;

	if (!size || !count) {
		return 0;
	}
	count = MIN(count, (stream->base.input.size - stream->offset) / size);
	count = MIN(count, INT_MAX / size);
	if (read_bytes(stream, dst, count * size) < 0) {
		/* Tremor distinguishes a failed fread from EOF through errno. */
		errno = EIO;
		return 0;
	}
	return count;
}

static int vorbis_seek(void *ctx, ogg_int64_t offset, int whence)
{
	return seek_bytes(ctx, offset, whence);
}

static long vorbis_tell(void *ctx)
{
	return ((struct ogg_file *)ctx)->offset;
}

static int open_vorbis(struct ogg_file *stream, struct pcm_stream_format *pcm)
{
	const ov_callbacks io = {
		.read_func = vorbis_read,
		.seek_func = vorbis_seek,
		.tell_func = vorbis_tell,
	};
	OggVorbis_File *vf = &stream->vorbis;

	if (stream->base.input.size > LONG_MAX) {
		return -EFBIG;
	}
	if (ov_open_callbacks(stream, vf, NULL, 0, io)) {
		return -EBADMSG;
	}
	stream->codec = AUDIO_READER_VORBIS;
	long links = ov_streams(vf);

	for (long i = 0; i < links; ++i) {
		const vorbis_info *info = ov_info(vf, i);

		if (!info || info->rate <= 0 || (uint64_t)info->rate > UINT32_MAX ||
		    info->channels < 1) {
			return -EBADMSG;
		}
		if (info->channels > UINT8_MAX || (i && (info->rate != pcm->sample_rate ||
						 info->channels != pcm->channels))) {
			return -ENOTSUP;
		}
		pcm->sample_rate = info->rate;
		pcm->channels = info->channels;
	}
	int64_t frames = ov_pcm_total(vf, -1);

	if (links < 1 || frames <= 0) {
		return -EBADMSG;
	}
	stream->base.info.total_frames = frames;
	return 0;
}
#endif

#if defined(CONFIG_AUDIO_READER_OPUS)
static int opus_read(void *ctx, unsigned char *dst, int bytes)
{
	struct ogg_file *stream = ctx;

	if (bytes < 0) {
		return -1;
	}
	return read_bytes(stream, dst, MIN((size_t)bytes, stream->base.input.size - stream->offset));
}

static int opus_seek(void *ctx, opus_int64 offset, int whence)
{
	return seek_bytes(ctx, offset, whence);
}

static opus_int64 opus_tell(void *ctx)
{
	return ((struct ogg_file *)ctx)->offset;
}

static int open_opus(struct ogg_file *stream, struct pcm_stream_format *pcm)
{
	static const OpusFileCallbacks io = {
		.read = opus_read,
		.seek = opus_seek,
		.tell = opus_tell,
	};
	int error;

	stream->opus = op_open_callbacks(stream, &io, NULL, 0, &error);
	if (!stream->opus) {
		return error == OP_EIMPL ? -ENOTSUP : -EBADMSG;
	}
	stream->codec = AUDIO_READER_OPUS;
	int links = op_link_count(stream->opus);

	for (int i = 0; i < links; ++i) {
		int channels = op_channel_count(stream->opus, i);

		if (channels < 1) {
			return -EBADMSG;
		}
		if (channels > UINT8_MAX || (i && channels != pcm->channels)) {
			return -ENOTSUP;
		}
		pcm->channels = channels;
	}
	int64_t frames = op_pcm_total(stream->opus, -1);

	if (links < 1 || frames <= 0) {
		return -EBADMSG;
	}
	pcm->sample_rate = 48000;
	stream->base.info.total_frames = frames;
	return 0;
}
#endif

static int ogg_open(struct audio_reader *r)
{
	struct ogg_file *stream = (struct ogg_file *)r;
	struct pcm_stream_format *pcm = &r->info.pcm;
	int rc;

	if (r->input.size > INT64_MAX) {
		return -EFBIG;
	}
	*pcm = (struct pcm_stream_format){.format = READER_S16, .valid_bits = 16};
	switch (r->info.format) {
#if defined(CONFIG_AUDIO_READER_VORBIS)
	case AUDIO_READER_VORBIS:
		rc = open_vorbis(stream, pcm);
		break;
#endif
#if defined(CONFIG_AUDIO_READER_OPUS)
	case AUDIO_READER_OPUS:
		rc = open_opus(stream, pcm);
		break;
#endif
	default:
		return -ENOTSUP;
	}
	if (rc) {
		return rc;
	}
	stream->remaining = r->info.total_frames;
	uint64_t limit = (uint64_t)UINT32_MAX * pcm->sample_rate / 1000;

	r->info.seekable = true;
	r->info.duration_ms = r->info.total_frames > limit ? UINT32_MAX :
		       r->info.total_frames * 1000 / pcm->sample_rate;
	return 0;
}

static int ogg_seek(struct audio_reader *r, uint64_t frame)
{
	struct ogg_file *stream = (struct ogg_file *)r;
	int rc;

	switch (stream->codec) {
#if defined(CONFIG_AUDIO_READER_VORBIS)
	case AUDIO_READER_VORBIS:
		rc = ov_pcm_seek(&stream->vorbis, frame);
		break;
#endif
#if defined(CONFIG_AUDIO_READER_OPUS)
	case AUDIO_READER_OPUS:
		rc = op_pcm_seek(stream->opus, frame);
		break;
#endif
	default:
		return -EINVAL;
	}
	if (rc) {
		return -EBADMSG;
	}
	stream->remaining = r->info.total_frames - frame;
	return 0;
}

static int ogg_read_pcm(struct audio_reader *r, uint8_t *dst, size_t *bytes)
{
	struct ogg_file *stream = (struct ogg_file *)r;
	size_t stride = r->stride;
	int capacity = MIN(*bytes, INT_MAX);
	long count;
	/* Both libraries write native 16-bit values. Permit byte-aligned callers. */
	int16_t scratch[UINT8_MAX];
	uint8_t *out = dst;

	if ((uintptr_t)dst % sizeof(int16_t)) {
		out = (uint8_t *)scratch;
		capacity = MIN(capacity, (int)sizeof(scratch));
	}
	capacity -= capacity % stride;
	switch (stream->codec) {
#if defined(CONFIG_AUDIO_READER_VORBIS)
	case AUDIO_READER_VORBIS:
		count = ov_read(&stream->vorbis, (char *)out, capacity, NULL);
		break;
#endif
#if defined(CONFIG_AUDIO_READER_OPUS)
	case AUDIO_READER_OPUS:
		/* op_read takes a sample capacity but returns frames per channel. */
		count = op_read(stream->opus, (opus_int16 *)out, capacity / sizeof(int16_t), NULL);
		if (count > 0) {
			count *= stride;
		}
		break;
#endif
	default:
		return -EINVAL;
	}
	if (count <= 0 || count > capacity || count % stride ||
	    count / stride > stream->remaining) {
		return -EBADMSG;
	}
	if (out != dst) {
		memcpy(dst, out, count);
	}
	stream->remaining -= count / stride;
	r->eof = !stream->remaining;
	*bytes = count;
	return 0;
}

static void ogg_close(struct audio_reader *r)
{
	struct ogg_file *stream = (struct ogg_file *)r;

	switch (stream->codec) {
#if defined(CONFIG_AUDIO_READER_VORBIS)
	case AUDIO_READER_VORBIS:
		ov_clear(&stream->vorbis);
		break;
#endif
#if defined(CONFIG_AUDIO_READER_OPUS)
	case AUDIO_READER_OPUS:
		op_free(stream->opus);
		break;
#endif
	default:
		break;
	}
	stream->codec = AUDIO_READER_UNKNOWN;
}

const struct reader_ops reader_ogg_ops = {
	.size = sizeof(struct ogg_file),
	.open = ogg_open,
	.read = ogg_read_pcm,
	.seek = ogg_seek,
	.close = ogg_close,
};
