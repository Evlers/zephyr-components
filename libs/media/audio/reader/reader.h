/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AUDIO_READER_INTERNAL_H_
#define AUDIO_READER_INTERNAL_H_

#include <zephyr/media/audio/reader.h>

#if defined(CONFIG_BIG_ENDIAN)
#define READER_S16 PCM_S16_BE
#define READER_S32 PCM_S32_BE
#else
#define READER_S16 PCM_S16_LE
#define READER_S32 PCM_S32_LE
#endif

struct audio_input {
	audio_reader_read_at_t read_at;
	void *ctx;
	const uint8_t *memory;
	uint64_t size;
	uint64_t start;
	int error;
};

/* Each codec embeds audio_reader as its first member. Read consumes a nonempty, frame-aligned span
 * and sets eof with the final bytes. Close must tolerate a partial open.
 * A missing seek method reopens the stream on rewind.
 */
struct reader_ops {
	size_t size;
	int (*open)(struct audio_reader *r);
	int (*read)(struct audio_reader *r, uint8_t *dst, size_t *bytes);
	int (*seek)(struct audio_reader *r, uint64_t frame);
	void (*close)(struct audio_reader *r);
};

struct audio_reader {
	struct audio_input input;
	struct audio_reader_info info;
	const struct reader_ops *ops;
	uint64_t position;
	size_t stride;
	bool eof;
};

extern const struct reader_ops reader_wav_ops;
extern const struct reader_ops reader_mp3_ops;
extern const struct reader_ops reader_aac_ops;
extern const struct reader_ops reader_flac_ops;
extern const struct reader_ops reader_ogg_ops;

/**
 * @brief Read a bounded byte range and retain the first callback failure.
 *
 * @param ctx Internal audio input.
 * @param offset Absolute byte offset.
 * @param[out] dst Destination buffer.
 * @param bytes Exact length requested.
 *
 * @retval 0 Complete read.
 * @return Negative input error.
 */
int reader_read_at(void *ctx, uint64_t offset, void *dst, size_t bytes);

/**
 * @brief Identify the first Ogg logical stream and validate the final page.
 *
 * @param[in,out] in Open input.
 * @param[out] format Detected codec.
 *
 * @retval 0 Valid boundaries and recognized codec.
 * @return Negative format or input error.
 */
int reader_ogg_probe(struct audio_input *in, enum audio_reader_format *format);

#endif /* AUDIO_READER_INTERNAL_H_ */
