/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "reader.h"

const char *audio_reader_format_name(enum audio_reader_format format)
{
	switch (format) {
	case AUDIO_READER_WAV:
		return "WAV";
	case AUDIO_READER_FLAC:
		return "FLAC";
	case AUDIO_READER_VORBIS:
		return "Ogg Vorbis";
	case AUDIO_READER_OPUS:
		return "Ogg Opus";
	case AUDIO_READER_MP3:
		return "MP3";
	case AUDIO_READER_ADTS:
		return "AAC (ADTS)";
	case AUDIO_READER_M4A:
		return "M4A (AAC-LC)";
	default:
		return "unknown";
	}
}

int reader_read_at(void *ctx, uint64_t offset, void *dst, size_t bytes)
{
	struct audio_input *in = ctx;

	if (in->error) {
		return in->error;
	}
	if (offset > in->size || bytes > in->size - offset) {
		in->error = -EIO;
		return in->error;
	}
	if (!bytes) {
		return 0;
	}
	if (in->memory) {
		memcpy(dst, in->memory + (size_t)offset, bytes);
		return 0;
	}
	int rc = in->read_at(in->ctx, offset, dst, bytes);

	in->error = rc > 0 ? -EIO : rc;
	return in->error;
}

static int probe(struct audio_input *in, enum audio_reader_format *format)
{
	uint8_t h[12];
	int rc;

	/* MP3, ADTS and FLAC may start with ID3v2. Skip tag payloads without
	 * allocating or scanning them. An ID3v2.4 footer adds ten bytes.
	 */
	for (;;) {
		uint64_t left = in->size - in->start;
		size_t len = left < sizeof(h) ? (size_t)left : sizeof(h);

		if (len < 2) {
			return -EBADMSG;
		}
		rc = reader_read_at(in, in->start, h, len);
		if (rc) {
			return rc;
		}
		if (len >= 3 && !memcmp(h, "ID3", 3)) {
			if (len < 10 || h[3] < 2 || h[3] > 4 || h[4] == 0xff ||
			    ((h[6] | h[7] | h[8] | h[9]) & 0x80)) {
				return -EBADMSG;
			}
			uint32_t tag = ((uint32_t)h[6] << 21) | (h[7] << 14) |
				       (h[8] << 7) | h[9];

			tag += h[3] == 4 && (h[5] & 0x10) ? 20 : 10;
			if (tag > left) {
				return -EBADMSG;
			}
			in->start += tag;
			continue;
		}
		if (len >= 4 && !memcmp(h, "fLaC", 4)) {
			*format = AUDIO_READER_FLAC;
#if defined(CONFIG_AUDIO_READER_OGG)
		} else if (!in->start && len >= 4 && !memcmp(h, "OggS", 4)) {
			return reader_ogg_probe(in, format);
#endif
		} else if (h[0] == 0xff && (h[1] & 0xf6) == 0xf0) {
			*format = AUDIO_READER_ADTS;
		} else if (h[0] == 0xff && (h[1] & 0xe6) == 0xe2) {
			*format = AUDIO_READER_MP3;
		} else if (!in->start && len == 12 && !memcmp(h, "RIFF", 4) &&
			   !memcmp(h + 8, "WAVE", 4)) {
			*format = AUDIO_READER_WAV;
		} else if (!in->start && len >= 8 && !memcmp(h + 4, "ftyp", 4)) {
			*format = AUDIO_READER_M4A;
		} else {
			return -ENOTSUP;
		}
		return 0;
	}
}

static const struct reader_ops *const adapters[AUDIO_READER_FORMAT_COUNT] = {
	[AUDIO_READER_UNKNOWN] = NULL,
#if defined(CONFIG_AUDIO_READER_WAV)
	[AUDIO_READER_WAV] = &reader_wav_ops,
#endif
#if defined(CONFIG_AUDIO_READER_MP3)
	[AUDIO_READER_MP3] = &reader_mp3_ops,
#endif
#if defined(CONFIG_AUDIO_READER_ADTS)
	[AUDIO_READER_ADTS] = &reader_aac_ops,
#endif
#if defined(CONFIG_AUDIO_READER_M4A)
	[AUDIO_READER_M4A] = &reader_aac_ops,
#endif
#if defined(CONFIG_AUDIO_READER_FLAC)
	[AUDIO_READER_FLAC] = &reader_flac_ops,
#endif
#if defined(CONFIG_AUDIO_READER_VORBIS)
	[AUDIO_READER_VORBIS] = &reader_ogg_ops,
#endif
#if defined(CONFIG_AUDIO_READER_OPUS)
	[AUDIO_READER_OPUS] = &reader_ogg_ops,
#endif
};

void audio_reader_close(struct audio_reader *r)
{
	if (r) {
		if (r->ops->close) {
			r->ops->close(r);
		}
		free(r);
	}
}

static int open_input(struct audio_reader **out, struct audio_input input)
{
	if (!out) {
		return -EINVAL;
	}
	*out = NULL;
	if (!input.memory && !input.read_at) {
		return -EINVAL;
	}
	enum audio_reader_format format;
	int rc = probe(&input, &format);

	if (rc) {
		return rc;
	}
	const struct reader_ops *ops = adapters[format];

	if (!ops) {
		return -ENOTSUP;
	}
	struct audio_reader *r = calloc(1, ops->size);

	if (!r) {
		return -ENOMEM;
	}
	r->ops = ops;
	r->input = input;
	r->info.format = format;
	rc = ops->open(r);
	r->stride = pcm_frame_bytes(&r->info.pcm);
	if (r->input.error || rc || !r->stride) {
		rc = r->input.error ? r->input.error : rc;
		audio_reader_close(r);
		return rc ? rc : -EBADMSG;
	}
	*out = r;
	return 0;
}

int audio_reader_open(struct audio_reader **out, audio_reader_read_at_t read_at, void *ctx,
		      uint64_t size)
{
	return open_input(out, (struct audio_input){.read_at = read_at, .ctx = ctx, .size = size});
}

int audio_reader_open_memory(struct audio_reader **out, const void *data, size_t size)
{
	return open_input(out, (struct audio_input){.memory = data, .size = size});
}

const struct audio_reader_info *audio_reader_get_info(const struct audio_reader *r)
{
	return r ? &r->info : NULL;
}

uint64_t audio_reader_tell(const struct audio_reader *r)
{
	return r ? r->position : 0;
}

bool audio_reader_eof(const struct audio_reader *r)
{
	return r && r->eof;
}

int audio_reader_seek(struct audio_reader *r, uint64_t frame)
{
	if (!r) {
		return -EINVAL;
	}
	if (r->input.error) {
		return r->input.error;
	}
	if (frame && !r->info.seekable) {
		return -ENOTSUP;
	}
	if (frame > r->info.total_frames) {
		return -ERANGE;
	}
	/* Some codec seek functions reject the exclusive end position. */
	bool end = frame && frame == r->info.total_frames;
	int rc = 0;

	if (!end && r->ops->seek) {
		rc = r->ops->seek(r, frame);
	} else if (!end) {
		if (r->ops->close) {
			r->ops->close(r);
		}
		rc = r->ops->open(r);
	}


	if (r->input.error || rc) {
		r->input.error = r->input.error ? r->input.error : rc;
		return r->input.error;
	}
	r->eof = end;
	r->position = frame;
	return 0;
}

int audio_reader_read(struct audio_reader *r, void *dst, size_t capacity, size_t *frames)
{
	if (!frames) {
		return -EINVAL;
	}
	*frames = 0;
	if (!r || !dst || !capacity || capacity > SIZE_MAX / r->stride) {
		return -EINVAL;
	}
	if (r->input.error) {
		return r->input.error;
	}
	size_t limit = capacity * r->stride;
	size_t done = 0;

	while (!r->eof && done < limit) {
		size_t bytes = limit - done;
		int rc = r->ops->read(r, (uint8_t *)dst + done, &bytes);

		if (r->input.error) {
			return r->input.error;
		}
		if (rc || !bytes || bytes > limit - done || bytes % r->stride) {
			r->input.error = rc ? rc : -EIO;
			return r->input.error;
		}
		done += bytes;
	}
	*frames = done / r->stride;
	r->position += *frames;
	return 0;
}
