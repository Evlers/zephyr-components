/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/media/audio/codecs/wav.h>

#include "reader.h"

struct wav_file {
	struct audio_reader base;
	struct wav_info info;
	uint64_t remaining;
};

static int wav_open(struct audio_reader *r)
{
	struct wav_file *wav = (struct wav_file *)r;
	int rc = wav_parse(&wav->info, reader_read_at, &r->input, r->input.size);

	if (rc) {
		return rc;
	}
	wav->remaining = wav->info.data_size;
	r->info.pcm = wav->info.pcm;
	r->info.seekable = true;
	r->info.total_frames = wav->remaining / wav->info.block_align;
	uint32_t rate = r->info.pcm.sample_rate;
	uint64_t limit = (uint64_t)UINT32_MAX * rate / 1000;

	r->info.duration_ms = r->info.total_frames > limit ? UINT32_MAX :
			      r->info.total_frames * 1000 / rate;
	return 0;
}

static int wav_seek(struct audio_reader *r, uint64_t frame)
{
	struct wav_file *wav = (struct wav_file *)r;

	wav->remaining = wav->info.data_size - frame * r->stride;
	return 0;
}

static int wav_read(struct audio_reader *r, uint8_t *dst, size_t *bytes)
{
	struct wav_file *wav = (struct wav_file *)r;
	uint64_t offset = wav->info.data_offset + (wav->info.data_size - wav->remaining);

	if (*bytes > wav->remaining) {
		*bytes = wav->remaining;
	}
	int rc = reader_read_at(&r->input, offset, dst, *bytes);

	if (!rc) {
		wav->remaining -= *bytes;
		r->eof = !wav->remaining;
	}
	return rc;
}

const struct reader_ops reader_wav_ops = {
	.size = sizeof(struct wav_file),
	.open = wav_open,
	.read = wav_read,
	.seek = wav_seek,
};
