/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Feed bounded byte ranges to the streaming decoder.
 */

#include <errno.h>
#include <string.h>

#include <zephyr/media/audio/codecs/mp3.h>
#include <zephyr/sys/util.h>

#include "reader.h"

struct mp3_file {
	struct audio_reader base;
	struct mp3_decoder decoder;
	uint8_t input[4096];
	uint64_t cursor;
	size_t pos;
	size_t end;
	int16_t pcm[MP3_PCM_CAPACITY];
	size_t offset;
	size_t available;
	uint32_t rate;
	uint8_t channels;
};

static int next_frame(struct mp3_file *stream, struct audio_input *in)
{
	struct mp3_result result;

	for (;;) {
		if (stream->pos == stream->end) {
			size_t n = MIN(in->size - stream->cursor, sizeof(stream->input));
			int rc = reader_read_at(in, stream->cursor, stream->input, n);

			if (rc) {
				return rc;
			}
			stream->cursor += n;
			stream->pos = 0;
			stream->end = n;
		}

		size_t left = stream->end - stream->pos;
		const uint8_t *data = left ? stream->input + stream->pos : NULL;
		int ret = mp3_decoder_decode(&stream->decoder, data, left, stream->pcm,
					     ARRAY_SIZE(stream->pcm), &result);

		if (ret < 0) {
			return ret;
		}
		stream->pos += result.consumed;
		if (result.samples) {
			stream->offset = 0;
			stream->available = result.samples * sizeof(int16_t);
			stream->rate = result.sample_rate;
			stream->channels = result.channels;
			return 0;
		}
	}
}

static int mp3_open(struct audio_reader *r)
{
	struct mp3_file *stream = (struct mp3_file *)r;
	int rc = mp3_decoder_init(&stream->decoder);

	if (!rc) {
		stream->cursor = r->input.start;
		stream->pos = 0;
		stream->end = 0;
		stream->available = 0;
		rc = next_frame(stream, &r->input);
	}
	if (rc) {
		return rc == -ENODATA ? -EBADMSG : rc;
	}
	r->info.pcm = (struct pcm_stream_format){
		.sample_rate = stream->rate,
		.channels = stream->channels,
		.format = READER_S16,
		.valid_bits = 16,
	};
	return 0;
}

static int mp3_read(struct audio_reader *r, uint8_t *dst, size_t *bytes)
{
	struct mp3_file *stream = (struct mp3_file *)r;

	*bytes = MIN(*bytes, stream->available);
	memcpy(dst, (uint8_t *)stream->pcm + stream->offset, *bytes);
	stream->offset += *bytes;
	stream->available -= *bytes;
	if (stream->available) {
		return 0;
	}
	/* Look ahead to report EOF even when the last frame fills the request. */
	int rc = next_frame(stream, &r->input);

	if (rc == -ENODATA) {
		r->eof = true;
		return 0;
	}
	if (!rc && (stream->rate != r->info.pcm.sample_rate ||
		    stream->channels != r->info.pcm.channels)) {
		return -ENOTSUP;
	}
	return rc;
}

const struct reader_ops reader_mp3_ops = {
	.size = sizeof(struct mp3_file),
	.open = mp3_open,
	.read = mp3_read,
};
