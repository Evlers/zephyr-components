/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/media/audio/pcm.h>

static const struct {
	const char *name;
	uint8_t bytes;
} encodings[] = {
	[PCM_U8] = {"U8", 1},           [PCM_S16_LE] = {"S16_LE", 2},
	[PCM_S16_BE] = {"S16_BE", 2},   [PCM_S24_3LE] = {"S24_3LE", 3},
	[PCM_S24_3BE] = {"S24_3BE", 3}, [PCM_S32_LE] = {"S32_LE", 4},
	[PCM_S32_BE] = {"S32_BE", 4},   [PCM_F32_LE] = {"F32_LE", 4},
	[PCM_F32_BE] = {"F32_BE", 4},   [PCM_F64_LE] = {"F64_LE", 8},
	[PCM_F64_BE] = {"F64_BE", 8},
};

size_t pcm_sample_bytes(enum pcm_format format)
{
	if ((unsigned)format >= sizeof(encodings) / sizeof(encodings[0])) {
		return 0;
	}
	return encodings[format].bytes;
}

const char *pcm_format_name(enum pcm_format format)
{
	return pcm_sample_bytes(format) ? encodings[format].name : "unknown";
}

size_t pcm_frame_bytes(const struct pcm_stream_format *fmt)
{
	if (!fmt || !fmt->sample_rate || !fmt->channels || (unsigned)fmt->layout > PCM_PLANAR ||
	    (unsigned)fmt->alignment > PCM_LSB) {
		return 0;
	}
	size_t bytes = pcm_sample_bytes(fmt->format);
	unsigned bits = bytes * 8U;
	uint32_t mask = fmt->channel_mask;
	unsigned count = 0;

	while (mask) {
		mask &= mask - 1U;
		count++;
	}
	if ((count && count != fmt->channels) || fmt->valid_bits > bits ||
	    ((fmt->format == PCM_U8 || fmt->format >= PCM_F32_LE) && fmt->valid_bits &&
	     fmt->valid_bits != bits)) {
		return 0;
	}
	return bytes * fmt->channels;
}
