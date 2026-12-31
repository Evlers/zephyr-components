/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>

#include <zephyr/media/audio/player.h>

int audio_player_render_init(struct audio_player *player, struct audio_reader *reader,
			     const struct audio_player_config *config)
{
	const struct audio_reader_info *info = audio_reader_get_info(reader);
	struct pcm_converter converter;

	if (!player || !info || !config) {
		return -EINVAL;
	}
	const struct pcm_stream_format *in = &info->pcm;
	const struct pcm_stream_format *out = &config->output;
	size_t input_bytes = pcm_frame_bytes(in);
	size_t output_bytes = pcm_frame_bytes(out);

	if (!input_bytes || !output_bytes) {
		return -EINVAL;
	}
	if (out->layout != PCM_INTERLEAVED) {
		return -ENOTSUP;
	}
	int rc = pcm_converter_init(&converter, in, out, config->map);

	if (rc) {
		return rc;
	}
	/* Preserve the converter's handling of padding and unused low bits. */
	unsigned int bits = 8U * pcm_sample_bytes(in->format);
	bool direct = config->map == PCM_MAP_AUTO && in->channels == out->channels &&
		      in->format == out->format && (!in->valid_bits || in->valid_bits == bits) &&
		      (!out->valid_bits || out->valid_bits == bits);
	size_t chunk = config->scratch_size / input_bytes;

	if (!direct && (!chunk || !config->scratch)) {
		return -ENOBUFS;
	}
	*player = (struct audio_player){
		.reader = reader,
		.config = *config,
		.converter = converter,
		.frame_bytes = output_bytes,
		.chunk_frames = direct ? SIZE_MAX : chunk,
		.direct = direct,
	};
	return 0;
}

int audio_player_seek(struct audio_player *player, uint64_t frame)
{
	if (!player || !player->reader) {
		return -EINVAL;
	}
	if (player->error) {
		return player->error;
	}
	return audio_reader_seek(player->reader, frame);
}

static int read_chunk(struct audio_player *p, uint8_t *dst, size_t capacity, size_t *frames)
{
	void *input = p->direct ? dst : p->config.scratch;
	size_t count = capacity < p->chunk_frames ? capacity : p->chunk_frames;
	int rc = audio_reader_read(p->reader, input, count, frames);

	if (rc || !*frames) {
		return rc ? rc : -EIO;
	}
	if (p->direct) {
		return 0;
	}
	const void *src[] = {input};
	void *out[] = {dst};

	return pcm_convert_frames(&p->converter, src, *frames, out, capacity);
}

/* Copy only complete periods already rendered into this block. The reader
 * stays at EOF until a partial repeat requires an actual rewind.
 */
static size_t repeat_period(struct audio_player *p, uint8_t *dst, size_t done, size_t capacity)
{
	uint64_t period = audio_reader_tell(p->reader);

	if (!period || period > done) {
		return done;
	}
	size_t count = (capacity - done) / (size_t)period;
	size_t bytes = (size_t)period * p->frame_bytes;
	uint8_t *start = dst + done * p->frame_bytes;

	p->loops += (uint32_t)count;
	/* Double the copied span on each pass, including one-frame loops. */
	size_t remaining = count * bytes;

	while (remaining) {
		size_t n = remaining < bytes ? remaining : bytes;

		memcpy(start, start - bytes, n);
		start += n;
		remaining -= n;
		if (remaining > bytes) {
			bytes *= 2;
		}
	}
	return done + count * (size_t)period;
}

int audio_player_render(struct audio_player *player, void *dst, size_t capacity,
			size_t *frames, bool *last)
{
	size_t done = 0;
	uint8_t *block = dst;

	if (!frames) {
		return -EINVAL;
	}
	*frames = 0;
	if (!last) {
		return -EINVAL;
	}
	*last = false;
	if (!player || !player->reader || !dst || !capacity || !player->frame_bytes ||
	    capacity > SIZE_MAX / player->frame_bytes) {
		return -EINVAL;
	}
	if (player->error) {
		return player->error;
	}
	while (done < capacity) {
		size_t n;

		if (player->config.cancelled && player->config.cancelled(player->config.ctx)) {
			player->error = -ECANCELED;
			return player->error;
		}
		if (audio_reader_eof(player->reader)) {
			if (!player->config.loop) {
				break;
			}
			player->error = audio_reader_seek(player->reader, 0);
			if (player->error) {
				return player->error;
			}
			player->loops++;
		}
		player->error = read_chunk(player, block + done * player->frame_bytes,
					   capacity - done, &n);
		if (player->error) {
			return player->error;
		}
		done += n;
		if (player->config.loop && audio_reader_eof(player->reader)) {
			done = repeat_period(player, block, done, capacity);
		}
	}
	if (done && done < capacity) {
		int silence = player->config.output.format == PCM_U8 ? 0x80 : 0;

		memset(block + done * player->frame_bytes, silence,
		       (capacity - done) * player->frame_bytes);
	}
	player->rendered += done;
	*frames = done;
	*last = !player->config.loop && audio_reader_eof(player->reader);
	return 0;
}
