/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef ZEPHYR_INCLUDE_MEDIA_AUDIO_PCM_H_
#define ZEPHYR_INCLUDE_MEDIA_AUDIO_PCM_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum pcm_format {
	PCM_U8,
	PCM_S16_LE,
	PCM_S16_BE,
	PCM_S24_3LE,
	PCM_S24_3BE,
	PCM_S32_LE,
	PCM_S32_BE,
	PCM_F32_LE,
	PCM_F32_BE,
	PCM_F64_LE,
	PCM_F64_BE,
};

enum pcm_layout {
	PCM_INTERLEAVED,
	PCM_PLANAR
};
enum pcm_alignment {
	PCM_MSB,
	PCM_LSB
};
enum pcm_map {
	PCM_MAP_AUTO,
	PCM_MAP_LEFT,
	PCM_MAP_RIGHT,
	PCM_MAP_SWAP
};

struct pcm_stream_format {
	uint32_t sample_rate;
	uint32_t channel_mask; /**< WAVE speaker order, zero if unspecified. */
	uint16_t channels;
	uint8_t valid_bits; /**< Zero uses the entire sample container. */
	enum pcm_format format;
	enum pcm_layout layout;
	enum pcm_alignment alignment; /**< Placement of integer valid bits in the container. */
};

/**
 * @brief Get the storage size of a sample.
 *
 * @param format Container encoding.
 *
 * @return Bytes per value, or zero for an unknown format.
 */
size_t pcm_sample_bytes(enum pcm_format format);

/**
 * @brief Validate a stream and get the aggregate size of one frame.
 *
 * @param fmt Stream description.
 *
 * @return Bytes across all channels, or zero for an invalid description.
 */
size_t pcm_frame_bytes(const struct pcm_stream_format *fmt);

/**
 * @brief Get the name of a sample container.
 *
 * @param format Container encoding.
 *
 * @return Static name or "unknown".
 */
const char *pcm_format_name(enum pcm_format format);

struct pcm_converter {
	struct pcm_stream_format src;
	struct pcm_stream_format dst;
	enum pcm_map map;
	uint32_t dither_seed; /**< Nonzero enables TPDF when built with CONFIG_PCM_DITHER. */
};

/**
 * @brief Prepare a synchronous converter with dithering off.
 *
 * Automatic mapping preserves channel order, duplicates mono or averages stereo.
 * Explicit selection and swapping operate on stereo. No resampling is performed.
 *
 * @param[out] c Caller-owned state. Serialize use of each instance.
 * @param src Input format.
 * @param dst Output format.
 * @param map Channel selection.
 *
 * @retval 0 Ready for conversion.
 * @retval -EINVAL Invalid description or mapping.
 * @retval -ENOTSUP Unsupported conversion, layout mapping or sample rate change.
 */
int pcm_converter_init(struct pcm_converter *c, const struct pcm_stream_format *src,
		       const struct pcm_stream_format *dst, enum pcm_map map);

/**
 * @brief Convert a whole number of frames without allocating storage.
 *
 * Supply one pointer for interleaved data or one per channel for planar data.
 * Each input plane must contain the requested frames. Output planes must be
 * disjoint from each other and all input planes. No partial frames are written.
 *
 * @param[in,out] c Initialized converter.
 * @param src Readable planes.
 * @param frames Input frame count.
 * @param[out] dst Writable planes.
 * @param capacity Available frames in each output plane.
 *
 * @retval 0 All frames converted.
 * @retval -EINVAL Invalid arguments, stream description or overlapping buffers.
 * @retval -ENOSPC Output too small.
 * @retval -EOVERFLOW Unrepresentable byte count.
 * @retval -ENOTSUP Unsupported encoding or dithering requested but unavailable.
 */
int pcm_convert_frames(struct pcm_converter *c, const void *const src[], size_t frames,
		       void *const dst[], size_t capacity);

/**
 * @brief Apply a linear gain ramp in place with saturated integer output.
 *
 * @param fmt PCM stream description.
 * @param[in,out] planes Writable data in the layout used by pcm_convert_frames().
 * @param frames Frame count. A single frame uses the final gain.
 * @param first Initial signed Q16 gain. Unity is 65536.
 * @param last Final signed Q16 gain.
 *
 * @retval 0 Ramp applied.
 * @retval -EINVAL Invalid format or planes.
 * @retval -ENOTSUP Encoding disabled in the build.
 * @retval -EOVERFLOW Unrepresentable byte count or more than INT32_MAX frames.
 */
int pcm_gain_ramp(const struct pcm_stream_format *fmt, void *const planes[], size_t frames,
		  int32_t first, int32_t last);

#ifdef __cplusplus
}
#endif
#endif /* ZEPHYR_INCLUDE_MEDIA_AUDIO_PCM_H_ */
