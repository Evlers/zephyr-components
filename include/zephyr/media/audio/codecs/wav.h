/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_WAV_H_
#define ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_WAV_H_

#include <zephyr/media/audio/pcm.h>

#ifdef __cplusplus
extern "C" {
#endif

struct wav_info {
	struct pcm_stream_format pcm; /**< Parsed audio format. */
	uint64_t data_offset;         /**< Byte offset of the first data frame. */
	uint64_t data_size;           /**< Data bytes, a multiple of block_align. */
	uint16_t block_align;         /**< Bytes per interleaved frame. */
};

/**
 * @brief Read an exact byte range from a seekable source.
 *
 * @param ctx Caller context.
 * @param offset Absolute byte offset.
 * @param[out] dst Destination buffer.
 * @param bytes Required byte count.
 *
 * @retval 0 Complete read.
 * @return Negative errno on short read or failure.
 */
typedef int (*wav_read_at_t)(void *ctx, uint64_t offset, void *dst, size_t bytes);

/**
 * @brief Read RIFF/WAVE PCM or IEEE float metadata without retaining the source.
 *
 * Unknown RIFF and data lengths (UINT32_MAX) use the supplied extent or the
 * RIFF boundary. Data must contain whole interleaved frames. RF64, RIFX and
 * compressed WAV are unsupported.
 *
 * @param[out] info Metadata written only on success.
 * @param read_at Exact range reader.
 * @param ctx Reader context.
 * @param size Available bytes from offset zero.
 *
 * @retval 0 Metadata ready.
 * @retval -EINVAL Invalid arguments or missing RIFF/WAVE signature.
 * @retval -EBADMSG Inconsistent metadata.
 * @retval -ENODATA Empty data chunk.
 * @retval -ENOTSUP Unsupported container or encoding.
 * @retval -EIO Truncated file.
 * @return Other negative reader error.
 */
int wav_parse(struct wav_info *info, wav_read_at_t read_at, void *ctx, uint64_t size);

#ifdef __cplusplus
}
#endif
#endif /* ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_WAV_H_ */
