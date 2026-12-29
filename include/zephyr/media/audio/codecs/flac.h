/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_FLAC_H_
#define ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_FLAC_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct flac_reader;

struct flac_info {
	uint64_t total_frames; /**< PCM frames, or zero when unknown. */
	uint32_t sample_rate;  /**< Samples per channel per second. */
	uint8_t channels;
	uint8_t bits_per_sample;
};

/**
 * @brief Fetch an exact range from a native FLAC stream.
 *
 * @param ctx Caller context.
 * @param offset Absolute byte offset from the fLaC signature.
 * @param[out] dst Destination buffer.
 * @param bytes Required number of bytes.
 *
 * @retval 0 Complete read.
 * @return Negative errno on failure or cancellation.
 */
typedef int (*flac_read_at_t)(void *ctx, uint64_t offset, void *dst, size_t bytes);

/**
 * @brief Open a native FLAC stream for sequential, fixed-format decoding.
 *
 * The reader uses the C library heap. Keep the input and context valid
 * until close. Use one thread per reader or serialize access externally.
 *
 * @param[out] out New reader, or NULL on failure.
 * @param read_at Exact-range input callback.
 * @param ctx Context passed to the callback.
 * @param size Length of the stream in bytes.
 * @param verify_md5 Check a nonzero STREAMINFO digest at normal EOF.
 * @param[out] info Stream description on success.
 *
 * @retval 0 Metadata accepted.
 * @retval -EINVAL Missing argument.
 * @retval -EBADMSG Invalid native stream or metadata.
 * @retval -ENOMEM Insufficient heap.
 * @return Negative input error.
 */
int flac_reader_open(struct flac_reader **out, flac_read_at_t read_at, void *ctx,
		     uint64_t size, bool verify_md5, struct flac_info *info);

/**
 * @brief Decode one FLAC block without reducing sample precision.
 *
 * Read through EOF for total length and optional MD5 validation. After
 * any error, close the reader. A short final block is legal.
 *
 * @param[in,out] r Open reader.
 * @param[out] pcm Borrowed, interleaved, native-endian, signed and
 *                 right-justified samples. Valid until the next call or close.
 * @param[out] frames PCM frames per channel, zero on clean EOF.
 *
 * @retval 0 Block or clean EOF.
 * @retval -EINVAL Invalid argument.
 * @retval -EBADMSG Corrupt, truncated or inconsistent stream.
 * @retval -ENOTSUP Format changed during decoding.
 * @retval -ENOMEM Insufficient heap.
 * @return Negative input error.
 */
int flac_reader_next(struct flac_reader *r, const int32_t **pcm, size_t *frames);

/**
 * @brief Release a reader, including one stopped before EOF.
 *
 * @param r Reader to release, or NULL.
 */
void flac_reader_close(struct flac_reader *r);

#ifdef __cplusplus
}
#endif

#endif /* ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_FLAC_H_ */
