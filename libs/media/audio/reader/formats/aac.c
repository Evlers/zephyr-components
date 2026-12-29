/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>

#include <zephyr/sys/util.h>

#include "aac_internal.h"

int reader_aac_unpack(struct aac_file *stream, size_t size)
{
	uint32_t frames;
#if defined(CONFIG_AUDIO_READER_AAC_PCM16)
	int rc = aac_decoder_decode(&stream->decoder, stream->packet, size,
				    stream->samples, &frames);

	stream->pcm = (const uint8_t *)stream->samples;
#else
	int rc = aac_decoder_decode_pcm24(&stream->decoder, stream->packet, size,
					  &stream->pcm, &frames);
#endif

	if (rc) {
		return rc;
	}
	if (frames != AAC_DECODER_FRAME_SAMPLES) {
		return -EBADMSG;
	}
	stream->available = frames * aac_decoder_channels(&stream->decoder) *
			    AAC_SAMPLE_BYTES;
	return 0;
}

static int next_frame(struct aac_file *stream, struct audio_input *in)
{
	stream->available = 0;
	switch (stream->format) {
#if defined(CONFIG_AUDIO_READER_ADTS)
	case AUDIO_READER_ADTS:
		return reader_adts_next(stream, in);
#endif
#if defined(CONFIG_AUDIO_READER_M4A)
	case AUDIO_READER_M4A:
		return reader_m4a_next(stream, in);
#endif
	default:
		return -ENOTSUP;
	}
}

static int prime(struct aac_file *stream, struct audio_input *in)
{
	stream->silence = 0;
#if defined(CONFIG_AUDIO_READER_ADTS)
	if (stream->format == AUDIO_READER_ADTS) {
		stream->adts.offset = in->start;
	}
#endif
	int rc = next_frame(stream, in);

	if (rc) {
		return rc;
	}
	return stream->available ? 0 : -EBADMSG;
}

static int aac_seek(struct audio_reader *r, uint64_t frame)
{
	struct aac_file *stream = (struct aac_file *)r;

	(void)frame;
#if defined(CONFIG_AUDIO_READER_M4A)
	if (stream->format == AUDIO_READER_M4A) {
		struct m4a_track *track = &stream->m4a;
		int rc = aac_decoder_configure(&stream->decoder, track->info->audio_config,
					       track->info->audio_config_size);

		if (rc) {
			return rc;
		}
		track->index = 0;
		track->cursor = 0;
	}
#endif
	/* ADTS reads the first header again and reconfigures there. */
	return prime(stream, &r->input);
}

static int aac_open(struct audio_reader *r)
{
	struct aac_file *stream = (struct aac_file *)r;
	struct audio_input *in = &r->input;
	int rc = aac_decoder_init(&stream->decoder);

	if (rc) {
		return rc;
	}
	stream->format = r->info.format;
#if defined(CONFIG_AUDIO_READER_M4A)
	if (stream->format == AUDIO_READER_M4A) {
		rc = reader_m4a_open(stream, in, &r->info.duration_ms);

		if (rc) {
			return rc;
		}
	}
#endif
	rc = prime(stream, in);

	if (rc) {
		return rc;
	}
	r->info.pcm = (struct pcm_stream_format){
		.sample_rate = aac_decoder_sample_rate(&stream->decoder),
		.channels = aac_decoder_channels(&stream->decoder),
		.format = AAC_SAMPLE_BYTES == 2 ? READER_S16 : PCM_S24_3LE,
		.valid_bits = AAC_SAMPLE_BYTES * 8U,
	};
	return 0;
}

static int aac_read(struct audio_reader *r, uint8_t *dst, size_t *bytes)
{
	struct aac_file *stream = (struct aac_file *)r;

	if (stream->silence) {
		*bytes = MIN(stream->silence, *bytes);
		memset(dst, 0, *bytes);
		stream->silence -= *bytes;
		return 0;
	}
	*bytes = MIN(stream->available, *bytes);
	memcpy(dst, stream->pcm, *bytes);
	stream->pcm += *bytes;
	stream->available -= *bytes;
	int rc = stream->available ? 0 : next_frame(stream, &r->input);

	r->eof = !rc && !stream->available;
	return rc;
}

const struct reader_ops reader_aac_ops = {
	.size = sizeof(struct aac_file),
	.open = aac_open,
	.read = aac_read,
	.seek = aac_seek,
};
