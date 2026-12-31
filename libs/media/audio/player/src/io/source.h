/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AUDIO_SOURCE_H_
#define AUDIO_SOURCE_H_

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/fs/fs.h>
#include <zephyr/media/audio/player.h>
#include <zephyr/sys/util.h>

/* Owned by the playback worker from open through close. */
struct audio_source {
	struct fs_file_t file;
	uint64_t pos;
	struct audio_reader *reader;
	struct audio_player player;
	uint8_t staging[CONFIG_AUDIO_PLAYER_BLOCK_BYTES] __aligned(8);
};

/**
 * @brief Open a file, detect the input format and prepare playback.
 *
 * @param[out] source File and playback session to initialize. Close it once on success.
 * @param path Absolute file path.
 * @param loop True to rewind at the end of the data chunk.
 *
 * @retval 0 Reader ready.
 * @return Negative filesystem, format or decoder error.
 */
int audio_source_open(struct audio_source *source, const char *path, bool loop);

/**
 * @brief Read one output PCM block and pad a short final block with zeros.
 *
 * @param[in,out] source Open file and playback session.
 * @param[out] block Destination PCM buffer.
 * @param size Block capacity in bytes, a multiple of the output PCM frame.
 * @param[out] last True when this block ends non-looping playback.
 *
 * @retval 0 One block is ready.
 * @retval -EINVAL Invalid or unaligned block size.
 * @retval -ENODATA No more blocks remain in a non-looping stream.
 * @retval -EIO Input ended before the declared payload.
 * @return Other negative filesystem or decoder error.
 */
int audio_source_read(struct audio_source *source, uint8_t *block, size_t size, bool *last);

/**
 * @brief Close the reader and its file exactly once.
 *
 * @param[in,out] source Reader returned by audio_source_open().
 *
 * @retval 0 File closed.
 * @return Negative filesystem error.
 */
int audio_source_close(struct audio_source *source);

#endif /* AUDIO_SOURCE_H_ */
