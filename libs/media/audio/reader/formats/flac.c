/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>

#include <zephyr/media/audio/codecs/flac.h>
#include <zephyr/sys/util.h>

#include "reader.h"

struct flac_file {
	struct audio_reader base;
	struct flac_reader *reader;
	struct flac_info info;
	const uint8_t *pcm;
	size_t available;
};

static int read_at(void *ctx, uint64_t offset, void *dst, size_t bytes)
{
	struct audio_input *in = ctx;

	return reader_read_at(in, in->start + offset, dst, bytes);
}

static int next_block(struct flac_file *stream)
{
	const int32_t *samples;
	size_t frames;
	int rc = flac_reader_next(stream->reader, &samples, &frames);

	if (rc) {
		return rc;
	}
	stream->pcm = (const uint8_t *)samples;
	stream->available = frames * stream->info.channels * sizeof(*samples);
	return 0;
}

static void flac_close(struct audio_reader *r)
{
	struct flac_file *stream = (struct flac_file *)r;

	flac_reader_close(stream->reader);
	stream->reader = NULL;
	stream->pcm = NULL;
	stream->available = 0;
}

static int flac_open(struct audio_reader *r)
{
	struct flac_file *stream = (struct flac_file *)r;
	struct audio_input *in = &r->input;
	int rc = flac_reader_open(&stream->reader, read_at, in, in->size - in->start,
				  IS_ENABLED(CONFIG_AUDIO_READER_FLAC_MD5), &stream->info);

	if (rc) {
		return rc;
	}
	rc = next_block(stream);
	if (rc || !stream->available) {
		return rc ? rc : -EBADMSG;
	}
	const struct flac_info *info = &stream->info;

	r->info.pcm = (struct pcm_stream_format){
		.sample_rate = info->sample_rate,
		.channels = info->channels,
		.format = READER_S32,
		.valid_bits = info->bits_per_sample,
		.alignment = PCM_LSB,
	};
	r->info.total_frames = info->total_frames;
	r->info.duration_ms = MIN(info->total_frames * 1000U / info->sample_rate, UINT32_MAX);
	return 0;
}

static int flac_read(struct audio_reader *r, uint8_t *dst, size_t *bytes)
{
	struct flac_file *stream = (struct flac_file *)r;

	*bytes = MIN(*bytes, stream->available);
	memcpy(dst, stream->pcm, *bytes);
	stream->pcm += *bytes;
	stream->available -= *bytes;
	/* Verify the digest before publishing the last block. */
	int rc = stream->available ? 0 : next_block(stream);

	r->eof = !rc && !stream->available;
	return rc;
}

const struct reader_ops reader_flac_ops = {
	.size = sizeof(struct flac_file),
	.open = flac_open,
	.read = flac_read,
	.close = flac_close,
};
