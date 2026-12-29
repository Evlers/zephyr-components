/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/media/audio/pcm.h>

static struct pcm_stream_format fmt(enum pcm_format encoding, uint16_t channels)
{
	return (struct pcm_stream_format){
		.sample_rate = 48000, .channels = channels, .format = encoding};
}

static void convert(struct pcm_stream_format a, struct pcm_stream_format b, enum pcm_map map,
		    const void *input, void *output, size_t frames)
{
	struct pcm_converter c;

	assert(!pcm_converter_init(&c, &a, &b, map));
	assert(!pcm_convert_frames(&c, &input, frames, &output, frames));
}

static void matrix(void)
{
	struct pcm_stream_format u = fmt(PCM_U8, 1);
	const uint8_t input[] = {0, 1, 42, 127, 128, 129, 199, 255};
	uint8_t a[65], b[65], out[8];

	for (int i = PCM_U8; i <= PCM_F64_BE; i++) {
		for (int j = PCM_U8; j <= PCM_F64_BE; j++) {
			convert(u, fmt(i, 1), PCM_MAP_AUTO, input, a + 1, 8);
			convert(fmt(i, 1), fmt(j, 1), PCM_MAP_AUTO, a + 1, b + 1, 8);
			convert(fmt(j, 1), u, PCM_MAP_AUTO, b + 1, out, 8);
			assert(!memcmp(out, input, 8));
		}
	}
}

static void boundaries(void)
{
	struct pcm_stream_format s16 = fmt(PCM_S16_LE, 1), s32 = fmt(PCM_S32_LE, 1);
	const int32_t input[] = {INT32_MIN, -98304, -32768, -32767,   0,
				 32767,     32768,  98304,  INT32_MAX};
	const int16_t want[] = {-32768, -2, -1, 0, 0, 0, 1, 2, 32767};
	int16_t out[9];
	const float floats[] = {NAN, INFINITY, -INFINITY, -2, -1, -0.5f, 0.5f, 1, 2};
	const int16_t clipped[] = {0, 0, 0, -32768, -32768, -16384, 16384, 32767, 32767};
	uint8_t packed[] = {1, 2, 3, 0xff, 0xff, 0xff, 0, 0, 0x80};
	int32_t slots[3];

	convert(s32, s16, PCM_MAP_AUTO, input, out, 9);
	assert(!memcmp(out, want, sizeof(out)));
	convert(fmt(PCM_F32_LE, 1), s16, PCM_MAP_AUTO, floats, out, 9);
	assert(!memcmp(out, clipped, sizeof(out)));
	s32.valid_bits = 24;
	convert(fmt(PCM_S24_3LE, 1), s32, PCM_MAP_AUTO, packed, slots, 3);
	assert(slots[0] == 0x03020100 && slots[1] == -256 && slots[2] == INT32_MIN);
	s32.alignment = PCM_LSB;
	convert(fmt(PCM_S24_3LE, 1), s32, PCM_MAP_AUTO, packed, slots, 3);
	assert(slots[0] == 0x030201 && slots[1] == -1 && slots[2] == -8388608);
	uint8_t back[9];

	convert(s32, fmt(PCM_S24_3LE, 1), PCM_MAP_AUTO, slots, back, 3);
	assert(!memcmp(back, packed, 9));
	uint8_t be[4];
	convert(s16, fmt(PCM_S16_BE, 1), PCM_MAP_AUTO, clipped + 3, be, 2);
	assert(!memcmp(be, (uint8_t[]){128, 0, 128, 0}, 4));
}

static void channels(void)
{
	int16_t l[] = {1000, -2200}, r[] = {3000, -800};
	const void *src[] = {l, r};
	int16_t inter[4], mono[2], swapped[4];
	void *dst[] = {inter};
	struct pcm_converter c;
	struct pcm_stream_format stereo = fmt(PCM_S16_LE, 2), planar = stereo,
				 one = fmt(PCM_S16_LE, 1);

	planar.layout = PCM_PLANAR;
	assert(!pcm_converter_init(&c, &planar, &stereo, PCM_MAP_AUTO));
	assert(!pcm_convert_frames(&c, src, 2, dst, 2));
	assert(!memcmp(inter, (int16_t[]){1000, 3000, -2200, -800}, 8));
	convert(stereo, one, PCM_MAP_AUTO, inter, mono, 2);
	assert(mono[0] == 2000 && mono[1] == -1500);
	convert(stereo, one, PCM_MAP_LEFT, inter, mono, 2);
	assert(!memcmp(mono, l, 4));
	convert(stereo, one, PCM_MAP_RIGHT, inter, mono, 2);
	assert(!memcmp(mono, r, 4));
	convert(one, stereo, PCM_MAP_AUTO, l, swapped, 2);
	assert(!memcmp(swapped, (int16_t[]){1000, 1000, -2200, -2200}, 8));
	convert(stereo, stereo, PCM_MAP_SWAP, inter, swapped, 2);
	assert(!memcmp(swapped, (int16_t[]){3000, 1000, -800, -2200}, 8));
	assert(pcm_convert_frames(&c, src, 2, dst, 1) == -ENOSPC);
	assert(pcm_convert_frames(&c, src, SIZE_MAX, dst, SIZE_MAX) == -EOVERFLOW);
	dst[0] = l;
	assert(pcm_convert_frames(&c, src, 2, dst, 2) == -EINVAL);
	stereo.sample_rate++;
	assert(pcm_converter_init(&c, &planar, &stereo, PCM_MAP_AUTO) == -ENOTSUP);
	one.valid_bits = 17;
	assert(!pcm_frame_bytes(&one));
	int16_t many[] = {1, -2, 3, -4, 5, -6}, copy[6];

	convert(fmt(PCM_S16_LE, 6), fmt(PCM_S16_LE, 6), PCM_MAP_AUTO, many, copy, 1);
	assert(!memcmp(many, copy, sizeof(many)));
	const int32_t stereo32[] = {0, 1, 0, -1, 1, 2, -1, -2, 0, 65535};
	int32_t mono32[5];
	int16_t mono16[1];

	convert(fmt(PCM_S32_LE, 2), fmt(PCM_S32_LE, 1), PCM_MAP_AUTO, stereo32, mono32, 5);
	assert(!memcmp(mono32, (int32_t[]){1, -1, 2, -2, 32768}, sizeof(mono32)));
	const int32_t edge32[] = {0, 65535};

	convert(fmt(PCM_S32_LE, 2), fmt(PCM_S16_LE, 1), PCM_MAP_AUTO, edge32, mono16, 1);
	assert(mono16[0] == 0);
}

static void controls(void)
{
	struct pcm_stream_format s32 = fmt(PCM_S32_LE, 1), s16 = fmt(PCM_S16_LE, 1);
	int32_t p[] = {INT32_MIN, INT32_MAX, INT32_MAX};
	void *out[] = {p};
	struct pcm_converter c;

	assert(!pcm_gain_ramp(&s32, out, 3, 0, 131072));
	assert(!p[0] && p[1] == INT32_MAX && p[2] == INT32_MAX);
	assert(!pcm_gain_ramp(&s32, out, 3, -131072, -131072));
	assert(p[1] == INT32_MIN);
	assert(!pcm_converter_init(&c, &s32, &s16, PCM_MAP_AUTO));
	c.dither_seed = 1;
	int32_t zero[128] = {0};
	int16_t a[128], b[128];
	const void *src[] = {zero};

	out[0] = a;
	assert(!pcm_convert_frames(&c, src, 128, out, 128));
	assert(c.dither_seed != 1);
	c.dither_seed = 1;
	out[0] = b;
	assert(!pcm_convert_frames(&c, src, 128, out, 128));
	assert(!memcmp(a, b, sizeof(a)));
	assert(memcmp(a, zero, sizeof(a)));
}

int main(void)
{
	matrix();
	boundaries();
	channels();
	controls();
	puts("PCM: 121 conversions, precision, channels, bounds, fades and dither passed");
	return 0;
}
