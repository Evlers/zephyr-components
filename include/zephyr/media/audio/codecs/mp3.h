/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Streaming MPEG Audio Layer III decoder.
 */

#ifndef ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_MP3_H_
#define ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_MP3_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Maximum interleaved PCM16 values per Layer III frame. */
#define MP3_PCM_CAPACITY 2304U

/** Opaque caller-owned storage. Do not copy or move an initialized decoder. */
struct mp3_decoder {
	union {
		uint64_t alignment;
		unsigned char bytes[24U * 1024U];
	} storage;
};

/** Progress and output format for one decoder call. */
struct mp3_result {
	size_t consumed;      /**< Compressed bytes accepted from this chunk. */
	size_t samples;       /**< Total PCM16 values written across all channels. */
	uint32_t sample_rate; /**< Hz, or zero before the first valid header. */
	uint8_t channels;     /**< One or two, or zero while probing. */
};

/**
 * @brief Initialize or reset one MP3 stream, discarding all buffered data.
 *
 * Keep the decoder at a stable address. Serialize calls on each instance.
 * No heap allocation or teardown is required.
 *
 * @param[out] decoder Writable state for one stream.
 *
 * @retval 0 Ready for input.
 * @retval -EINVAL Missing decoder.
 */
int mp3_decoder_init(struct mp3_decoder *decoder);

/**
 * @brief Consume MP3 bytes or drain the stream into interleaved PCM16.
 *
 * Initialize first. Advance by result->consumed and present the unconsumed
 * suffix again. An initial format announcement can consume zero bytes.
 * At EOF pass NULL and zero repeatedly until -ENODATA. Callers may reuse
 * consumed input immediately. Reinitialize after errors or before replay.
 *
 * @param[in,out] decoder Initialized stream.
 * @param data Compressed input, or NULL when draining.
 * @param size Input bytes available, zero only at EOF.
 * @param[out] pcm Aligned output buffer, separate from input and state.
 * @param capacity Available int16_t elements, at least two.
 * @param[out] result Input progress, output count and stream format.
 *
 * @retval 0 Consumed input or produced PCM.
 * @retval 1 Initial format ready. Continue with the remaining input.
 * @retval -ENODATA Drain complete.
 * @retval -EINVAL Invalid arguments.
 * @retval -ENOSPC Output cannot hold a stereo sample pair.
 * @retval -EBADMSG Invalid frame, incomplete input, fewer audio frames than
 *                  declared by Xing/Info at EOF, or no audio header.
 * @retval -ENOTSUP Format changed within this stream.
 */
int mp3_decoder_decode(struct mp3_decoder *decoder, const uint8_t *data, size_t size,
		       int16_t *pcm, size_t capacity, struct mp3_result *result);

#ifdef __cplusplus
}
#endif

#endif /* ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_MP3_H_ */
