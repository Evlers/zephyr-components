/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MEDIA_PCM_PRIV_H_
#define MEDIA_PCM_PRIV_H_

#include <errno.h>
#include <stdbool.h>
#include <string.h>
#include <zephyr/media/audio/pcm.h>

struct pcm_type {
	size_t bytes;
	unsigned bits;
	unsigned shift;
	bool be;
	bool floating;
	bool biased;
};

#ifdef CONFIG_PCM_CONVERT_FLOAT64
typedef double pcm_real;
#else
typedef float pcm_real;
#endif

/**
 * @brief Resolve sample encoding and check build options.
 *
 * @param fmt Stream format.
 * @param[out] type Validated encoding.
 *
 * @retval 0 Supported.
 * @retval -EINVAL Invalid stream.
 * @retval -ENOTSUP Floating point format disabled.
 */
int pcm_resolve(const struct pcm_stream_format *fmt, struct pcm_type *type);

/**
 * @brief Load a signed integer as a full-scale Q31 value.
 *
 * @param t Integer encoding.
 * @param p Sample address.
 *
 * @return Normalized value.
 */
int32_t pcm_load_int(const struct pcm_type *t, const uint8_t *p);

/**
 * @brief Store a rounded and saturated Q31 value.
 *
 * @param t Integer encoding.
 * @param[out] p Sample address.
 * @param x Value with optional headroom.
 */
void pcm_store_int(const struct pcm_type *t, uint8_t *p, int64_t x);

#ifdef CONFIG_PCM_CONVERT_FLOAT
/**
 * @brief Read an integer or IEEE sample as a normalized value.
 *
 * @param t Sample encoding.
 * @param p Sample address.
 *
 * @return Sample or zero for non-finite input.
 */
pcm_real pcm_load_real(const struct pcm_type *t, const uint8_t *p);

/**
 * @brief Store a normalized sample.
 *
 * @param t Sample encoding.
 * @param[out] p Sample address.
 * @param x Normalized sample.
 */
void pcm_store_real(const struct pcm_type *t, uint8_t *p, pcm_real x);
#endif
#endif /* MEDIA_PCM_PRIV_H_ */
