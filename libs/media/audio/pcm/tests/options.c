/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <zephyr/media/audio/pcm.h>

int main(void)
{
	struct pcm_stream_format in = {.sample_rate = 48000, .channels = 1, .format = PCM_F64_LE};
	struct pcm_stream_format out = {.sample_rate = 48000, .channels = 1, .format = PCM_S32_LE};
	struct pcm_converter c;

	assert(pcm_converter_init(&c, &in, &out, PCM_MAP_AUTO) == -ENOTSUP);
	in.format = PCM_F32_LE;
#ifdef CONFIG_PCM_CONVERT_FLOAT
	float f[] = {8388609.f / 2147483648.f, -8388609.f / 2147483648.f, 1.f, -1.f};
	const void *src[] = {f};
	int32_t n[4];
	void *dst[] = {n};

	assert(!pcm_converter_init(&c, &in, &out, PCM_MAP_AUTO));
	assert(!pcm_convert_frames(&c, src, 4, dst, 4));
	assert(n[0] == 8388609 && n[1] == -8388609);
	assert(n[2] == INT32_MAX && n[3] == INT32_MIN);
	puts("PCM: binary32-only precision passed");
#else
	assert(pcm_converter_init(&c, &in, &out, PCM_MAP_AUTO) == -ENOTSUP);
	in.format = PCM_S16_LE;
	assert(!pcm_converter_init(&c, &in, &out, PCM_MAP_AUTO));
	in.channels = 2;
	assert(pcm_converter_init(&c, &in, &out, PCM_MAP_AUTO) == -ENOTSUP);
	puts("PCM: integer-only options passed");
#endif
	return 0;
}
