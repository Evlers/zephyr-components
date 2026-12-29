/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "pcm_priv.h"

int pcm_resolve(const struct pcm_stream_format *fmt, struct pcm_type *t)
{
	if (!pcm_frame_bytes(fmt)) {
		return -EINVAL;
	}
#ifndef CONFIG_PCM_CONVERT_FLOAT
	if (fmt->format >= PCM_F32_LE) {
		return -ENOTSUP;
	}
#endif
#ifndef CONFIG_PCM_CONVERT_FLOAT64
	if (fmt->format >= PCM_F64_LE) {
		return -ENOTSUP;
	}
#endif
	t->bytes = pcm_sample_bytes(fmt->format);
	t->bits = fmt->valid_bits ? fmt->valid_bits : t->bytes * 8U;
	t->shift = fmt->alignment == PCM_MSB ? t->bytes * 8U - t->bits : 0U;
	t->be = fmt->format == PCM_S16_BE || fmt->format == PCM_S24_3BE ||
		fmt->format == PCM_S32_BE || fmt->format == PCM_F32_BE || fmt->format == PCM_F64_BE;
	t->floating = fmt->format >= PCM_F32_LE;
	t->biased = fmt->format == PCM_U8;
	return 0;
}

static uint32_t load_word(const struct pcm_type *t, const uint8_t *p)
{
	uint32_t value = 0;

	for (size_t i = 0; i < t->bytes; i++) {
		value |= (uint32_t)p[t->be ? t->bytes - 1 - i : i] << (8U * i);
	}
	return value;
}

int32_t pcm_load_int(const struct pcm_type *t, const uint8_t *p)
{
	uint32_t value = load_word(t, p) >> t->shift;

	value <<= 32U - t->bits;
	return (int32_t)(t->biased ? value ^ 0x80000000U : value);
}

static void store_word(const struct pcm_type *t, uint8_t *p, uint32_t value)
{
	if (t->biased) {
		value ^= 0x80U;
	}
	value <<= t->shift;
	for (size_t i = 0; i < t->bytes; i++) {
		p[t->be ? t->bytes - 1 - i : i] = (uint8_t)(value >> (8U * i));
	}
}

static int64_t clip(int64_t x, unsigned bits)
{
	int64_t limit = INT64_C(1) << (bits - 1U);

	return x < -limit ? -limit : (x >= limit ? limit - 1 : x);
}

void pcm_store_int(const struct pcm_type *t, uint8_t *p, int64_t x)
{
	unsigned drop = 32U - t->bits;

	if (drop) {
		int64_t half = INT64_C(1) << (drop - 1U);

		x = x < 0 ? -((-x + half) >> drop) : (x + half) >> drop;
	}
	store_word(t, p, (uint32_t)clip(x, t->bits));
}

/* Store the rounded average of two Q31 samples without losing the half LSB. */
static void store_average(const struct pcm_type *t, uint8_t *p, int64_t x, int64_t y,
			  int64_t dither)
{
	unsigned drop = 32U - t->bits;
	int64_t sum = x + y + 2 * dither;
	int64_t half = INT64_C(1) << drop;

	sum = sum < 0 ? -((-sum + half) >> (drop + 1U)) : (sum + half) >> (drop + 1U);
	store_word(t, p, (uint32_t)clip(sum, t->bits));
}

#ifdef CONFIG_PCM_CONVERT_FLOAT
static void copy_float(uint8_t *dst, const uint8_t *src, const struct pcm_type *t)
{
	const uint16_t one = 1;
	bool reverse = (*(const uint8_t *)&one == 1) == t->be;

	for (size_t i = 0; i < t->bytes; ++i) {
		dst[i] = src[reverse ? t->bytes - 1 - i : i];
	}
}

pcm_real pcm_load_real(const struct pcm_type *t, const uint8_t *p)
{
	if (!t->floating) {
		return (pcm_real)pcm_load_int(t, p) / (pcm_real)2147483648.0f;
	}
#ifdef CONFIG_PCM_CONVERT_FLOAT64
	if (t->bytes == 8) {
		double v;

		copy_float((uint8_t *)&v, p, t);
		return __builtin_isfinite(v) ? v : 0;
	}
#endif
	float v;

	copy_float((uint8_t *)&v, p, t);
	return __builtin_isfinite(v) ? v : 0;
}

void pcm_store_real(const struct pcm_type *t, uint8_t *p, pcm_real x)
{
	if (!__builtin_isfinite(x)) {
		x = 0;
	}
	if (!t->floating) {
		pcm_real scale = (uint32_t)1 << (t->bits - 1U);

		x = x < -1 ? -1 : (x > 1 ? 1 : x);
		/* Adding half before truncation can round an exact odd integer
		 * to its even neighbor when binary32 spacing reaches one.
		 */
		pcm_real scaled = x * scale;
		int64_t value = (int64_t)scaled;
		pcm_real fraction = scaled - (pcm_real)value;

		value += (fraction >= (pcm_real)0.5f) - (fraction <= -(pcm_real)0.5f);

		store_word(t, p, (uint32_t)clip(value, t->bits));
		return;
	}
#ifdef CONFIG_PCM_CONVERT_FLOAT64
	if (t->bytes == 8) {
		copy_float(p, (const uint8_t *)&x, t);
		return;
	}
#endif
	float v = x > (pcm_real)__FLT_MAX__
			  ? __FLT_MAX__
			  : (x < -(pcm_real)__FLT_MAX__ ? -__FLT_MAX__ : (float)x);

	copy_float(p, (const uint8_t *)&v, t);
}
#endif

int pcm_converter_init(struct pcm_converter *c, const struct pcm_stream_format *src,
		       const struct pcm_stream_format *dst, enum pcm_map map)
{
	struct pcm_type type;
	int rc = pcm_resolve(src, &type);

	if (!c || (unsigned)map > PCM_MAP_SWAP) {
		return -EINVAL;
	}
	if (!rc) {
		rc = pcm_resolve(dst, &type);
	}
	if (rc) {
		return rc;
	}
	if (src->sample_rate != dst->sample_rate) {
		return -ENOTSUP;
	}
	if (map == PCM_MAP_AUTO && src->channels == dst->channels) {
		if (src->channel_mask && dst->channel_mask &&
		    src->channel_mask != dst->channel_mask) {
			return -ENOTSUP;
		}
	} else {
#ifndef CONFIG_PCM_CHANNEL_CONVERT
		return -ENOTSUP;
#else
		if (src->channels > 2 || dst->channels > 2 ||
		    (map != PCM_MAP_AUTO && src->channels != 2) ||
		    (map == PCM_MAP_SWAP && dst->channels != 2) ||
		    ((map == PCM_MAP_LEFT || map == PCM_MAP_RIGHT) && dst->channels != 1)) {
			return -ENOTSUP;
		}
#endif
	}
	*c = (struct pcm_converter){.src = *src, .dst = *dst, .map = map};
	return 0;
}

static bool overlaps(const void *a, size_t an, const void *b, size_t bn)
{
	uintptr_t x = (uintptr_t)a, y = (uintptr_t)b;

	return x <= y ? y - x < an : x - y < bn;
}

static int check_planes(const struct pcm_converter *c, const void *const src[], void *const dst[],
			size_t frames)
{
	size_t in = pcm_frame_bytes(&c->src), out = pcm_frame_bytes(&c->dst);
	unsigned ns = c->src.layout == PCM_PLANAR ? c->src.channels : 1;
	unsigned nd = c->dst.layout == PCM_PLANAR ? c->dst.channels : 1;

	if (frames > SIZE_MAX / in || frames > SIZE_MAX / out) {
		return -EOVERFLOW;
	}
	in = in * frames / ns;
	out = out * frames / nd;
	for (unsigned i = 0; i < nd; i++) {
		if (!dst[i]) {
			return -EINVAL;
		}
		for (unsigned j = 0; j < ns; j++) {
			if (!src[j] || overlaps(dst[i], out, src[j], in)) {
				return -EINVAL;
			}
		}
		for (unsigned j = 0; j < i; j++) {
			if (overlaps(dst[i], out, dst[j], out)) {
				return -EINVAL;
			}
		}
	}
	return 0;
}

#ifdef CONFIG_PCM_DITHER
static uint32_t random_word(uint32_t *state)
{
	uint32_t x = *state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return *state = x;
}
#endif

static const uint8_t *sample(const struct pcm_stream_format *fmt, const void *const planes[],
			     size_t frame, unsigned channel, size_t bytes)
{
	if (fmt->layout == PCM_PLANAR) {
		return (const uint8_t *)planes[channel] + frame * bytes;
	}
	return (const uint8_t *)planes[0] + (frame * fmt->channels + channel) * bytes;
}

int pcm_convert_frames(struct pcm_converter *c, const void *const src[], size_t frames,
		       void *const dst[], size_t capacity)
{
	struct pcm_type in, out;

	if (!c || !src || !dst) {
		return -EINVAL;
	}
	int rc = pcm_resolve(&c->src, &in);

	if (rc) {
		return rc;
	}
	rc = pcm_resolve(&c->dst, &out);
	if (rc) {
		return rc;
	}
	if (frames > capacity) {
		return -ENOSPC;
	}
#ifndef CONFIG_PCM_DITHER
	if (c->dither_seed) {
		return -ENOTSUP;
	}
#endif
	rc = check_planes(c, src, dst, frames);
	if (rc) {
		return rc;
	}
	bool mix = c->map == PCM_MAP_AUTO && c->src.channels == 2 && c->dst.channels == 1;
	bool planar = c->dst.layout == PCM_PLANAR;

	for (size_t f = 0; f < frames; f++) {
		for (unsigned ch = 0; ch < c->dst.channels; ch++) {
			unsigned from = c->src.channels == 1 ? 0 : ch;

			if (c->map == PCM_MAP_SWAP || c->map == PCM_MAP_RIGHT) {
				from ^= 1U;
			}
			const uint8_t *a = sample(&c->src, src, f, from, in.bytes);
			const uint8_t *b = mix ? sample(&c->src, src, f, 1, in.bytes) : NULL;
			uint8_t *p =
				planar ? (uint8_t *)dst[ch] + f * out.bytes
				       : (uint8_t *)dst[0] + (f * c->dst.channels + ch) * out.bytes;

#ifdef CONFIG_PCM_CONVERT_FLOAT
			if (in.floating || out.floating) {
				pcm_real x = pcm_load_real(&in, a);

				if (mix) {
					x = x * (pcm_real)0.5f +
					    pcm_load_real(&in, b) * (pcm_real)0.5f;
				}
				pcm_store_real(&out, p, x);
				continue;
			}
#endif
			int64_t x = pcm_load_int(&in, a);
			int64_t dither = 0;

#ifdef CONFIG_PCM_DITHER
			if (c->dither_seed && out.bits < in.bits) {
				dither = (int64_t)(random_word(&c->dither_seed) >> out.bits);
				dither -= (int64_t)(random_word(&c->dither_seed) >> out.bits);
			}
#endif
			if (mix) {
				store_average(&out, p, x, pcm_load_int(&in, b), dither);
			} else {
				pcm_store_int(&out, p, x + dither);
			}
		}
	}
	return 0;
}
