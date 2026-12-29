/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef ZEPHYR_INCLUDE_MEDIA_AUDIO_READER_H_
#define ZEPHYR_INCLUDE_MEDIA_AUDIO_READER_H_

#include <stdbool.h>
#include <zephyr/media/audio/pcm.h>

#ifdef __cplusplus
extern "C" {
#endif

struct audio_reader;

enum audio_reader_format {
	AUDIO_READER_UNKNOWN,
	AUDIO_READER_WAV,
	AUDIO_READER_MP3,
	AUDIO_READER_ADTS,
	AUDIO_READER_M4A,
	AUDIO_READER_FLAC,
	AUDIO_READER_VORBIS,
	AUDIO_READER_OPUS,
	AUDIO_READER_FORMAT_COUNT,
};

struct audio_reader_info {
	enum audio_reader_format format;
	struct pcm_stream_format pcm; /**< Interleaved samples in decoder channel order. */
	uint64_t total_frames; /**< Exact PCM length when known, otherwise zero. */
	uint32_t duration_ms; /**< Estimated duration, zero if unknown, capped at UINT32_MAX. */
	bool seekable; /**< Arbitrary frame positioning in addition to rewind. */
};

/** Read exactly bytes at offset. Return zero or a negative errno, including -ECANCELED. */
typedef int (*audio_reader_read_at_t)(void *ctx, uint64_t offset, void *dst, size_t bytes);

/**
 * @brief Detect and open a finite, random-access audio source.
 *
 * Serialize calls per reader. Keep the input unchanged and accessible until close.
 * The callback can be invoked during open, read and seek. The caller owns the input.
 *
 * @param[out] out New reader, set to NULL on failure.
 * @param read_at Exact byte-range reader.
 * @param ctx Opaque callback argument.
 * @param size Source length in bytes.
 *
 * @retval 0 Ready to read.
 * @retval -ENOTSUP Unknown or disabled format.
 * @retval -ENOMEM Allocation failed.
 * @return Other negative input or decoder error.
 */
int audio_reader_open(struct audio_reader **out, audio_reader_read_at_t read_at, void *ctx,
		      uint64_t size);

/**
 * @brief Open an encoded audio buffer without copying the entire file.
 *
 * @param[out] out New reader, set to NULL on failure.
 * @param data Immutable bytes retained until close.
 * @param size Length of the buffer in bytes.
 *
 * @retval 0 Ready to read.
 * @return Negative error as for audio_reader_open().
 */
int audio_reader_open_memory(struct audio_reader **out, const void *data, size_t size);

/**
 * @brief Inspect the decoded stream.
 *
 * @param reader Open reader.
 *
 * @return Borrowed metadata valid until close, or NULL for a NULL reader.
 */
const struct audio_reader_info *audio_reader_get_info(const struct audio_reader *reader);

/**
 * @brief Get a printable container and codec label.
 *
 * @param format Detected format.
 *
 * @return Static display label.
 */
const char *audio_reader_format_name(enum audio_reader_format format);

/**
 * @brief Read interleaved PCM without conversion, looping or padding.
 *
 * A frame contains one sample per channel. A short successful read indicates EOF.
 * On an input or decoder error discard the whole output and close the reader.
 *
 * @param[in,out] reader Open reader.
 * @param[out] dst Space for capacity times pcm_frame_bytes() bytes.
 * @param capacity Positive capacity in PCM frames.
 * @param[out] frames Valid frames, zero at EOF or on error.
 *
 * @retval 0 Read complete, including EOF.
 * @retval -EINVAL Invalid argument or size overflow.
 * @return Negative input or decoder error.
 */
int audio_reader_read(struct audio_reader *reader, void *dst, size_t capacity, size_t *frames);

/**
 * @brief Position the next read, discarding buffered PCM.
 *
 * All formats support rewind. Invalid or unsupported requests preserve position.
 * Opus seeks preserve frame position, but decoder history can change the
 * first samples relative to uninterrupted decoding or another seek.
 * Close the reader after an input or decoder failure.
 *
 * @param[in,out] reader Open reader.
 * @param frame Absolute PCM frame offset, zero to rewind.
 *
 * @retval 0 Reader positioned.
 * @retval -ERANGE Beyond the known length.
 * @retval -ENOTSUP Only rewind is supported.
 * @return Other negative input or decoder error.
 */
int audio_reader_seek(struct audio_reader *reader, uint64_t frame);

/**
 * @brief Query the next PCM frame offset.
 *
 * @param reader Open reader.
 *
 * @return Frames successfully returned since origin, adjusted by seeks.
 */
uint64_t audio_reader_tell(const struct audio_reader *reader);

/**
 * @brief Check for the end of decoded data, including an exact final block.
 *
 * @param reader Open reader.
 *
 * @return True if no more frames remain.
 */
bool audio_reader_eof(const struct audio_reader *reader);

/**
 * @brief Release the decoder and reader storage.
 *
 * @param[in] reader Reader to release, or NULL.
 */
void audio_reader_close(struct audio_reader *reader);

#ifdef __cplusplus
}
#endif

#endif /* ZEPHYR_INCLUDE_MEDIA_AUDIO_READER_H_ */
