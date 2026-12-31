/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>

#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "pcm_output.h"
#include "source.h"

LOG_MODULE_REGISTER(audio_player_source);

int audio_source_close(struct audio_source *source)
{
	int ret;

	audio_reader_close(source->reader);
	source->reader = NULL;
	source->player.reader = NULL;
	ret = fs_close(&source->file);

	if (ret != 0) {
		LOG_ERR("Audio file close failed (%d)", ret);
	}
	return ret;
}

static int file_read_at(void *ctx, uint64_t offset, void *dst, size_t bytes)
{
	struct audio_source *source = ctx;
	uint8_t *p = dst;

	if (pcm_output_cancelled()) {
		return -ECANCELED;
	}
	if (offset != source->pos) {
		if ((off_t)offset < 0 || (uint64_t)(off_t)offset != offset) {
			return -EOVERFLOW;
		}
		int rc = fs_seek(&source->file, (off_t)offset, FS_SEEK_SET);

		if (rc) {
			return rc;
		}
		source->pos = offset;
	}
	while (bytes) {
		ssize_t n = fs_read(&source->file, p, bytes);

		if (n <= 0) {
			return n < 0 ? (int)n : -EIO;
		}
		source->pos += n;
		p += n;
		bytes -= n;
		if (bytes && pcm_output_cancelled()) {
			return -ECANCELED;
		}
	}
	return 0;
}

static bool cancelled(void *ctx)
{
	(void)ctx;
	return pcm_output_cancelled();
}

static int prepare(struct audio_source *source, bool loop)
{
	int ret = fs_seek(&source->file, 0, FS_SEEK_END);

	if (ret) {
		return ret;
	}
	off_t size = fs_tell(&source->file);

	if (size < 0) {
		return (int)size;
	}
	source->pos = size;
	ret = audio_reader_open(&source->reader, file_read_at, source, size);
	if (ret) {
		return ret;
	}
	struct pcm_stream_format in = audio_reader_get_info(source->reader)->pcm;

	if (in.channels > 2 || (in.channel_mask &&
	    in.channel_mask != (in.channels == 2 ? 3U : 4U))) {
		return -ENOTSUP;
	}
	const bool be = IS_ENABLED(CONFIG_AUDIO_PLAYER_PCM_BIG_ENDIAN);
	const struct audio_player_config config = {
		.output = {
			.sample_rate = in.sample_rate,
			.channels = in.channels,
			.format = CONFIG_AUDIO_PLAYER_PCM_BITS == 16 ?
				  (be ? PCM_S16_BE : PCM_S16_LE) :
				  (be ? PCM_S32_BE : PCM_S32_LE),
			.valid_bits = CONFIG_AUDIO_PLAYER_PCM_BITS,
		},
		.loop = loop,
		.scratch = source->staging,
		.scratch_size = sizeof(source->staging),
		.cancelled = cancelled,
	};

	return audio_player_render_init(&source->player, source->reader, &config);
}

int audio_source_open(struct audio_source *source, const char *path, bool loop)
{
	memset(source, 0, sizeof(*source));
	fs_file_t_init(&source->file);
	int ret = fs_open(&source->file, path, FS_O_READ);

	if (ret) {
		return ret;
	}
	ret = prepare(source, loop);
	if (ret) {
		int close_ret = audio_source_close(source);

		/* Cancellation is normally reported as a successful stop. */
		if (ret == -ECANCELED && close_ret != 0) {
			return close_ret;
		}
	}
	return ret;
}

int audio_source_read(struct audio_source *source, uint8_t *block, size_t size, bool *last)
{
	size_t stride = source->player.frame_bytes;
	size_t frames;

	if (!stride || size % stride) {
		return -EINVAL;
	}
	int ret = audio_player_render(&source->player, block, size / stride, &frames, last);

	if (ret) {
		return ret;
	}
	return frames ? 0 : -ENODATA;
}
