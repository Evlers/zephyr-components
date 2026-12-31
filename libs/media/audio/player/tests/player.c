/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/media/audio/player.h>

/* Three distinct stereo frames, left negative, right positive. */
static const uint8_t wav[] = {
	'R', 'I', 'F', 'F', 48, 0, 0, 0, 'W', 'A', 'V', 'E',
	'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
	0x40, 0x1f, 0, 0, 0, 0x7d, 0, 0, 4, 0, 16, 0,
	'd', 'a', 't', 'a', 12, 0, 0, 0,
	0, 0x80, 0, 0x40, 0, 0x90, 0, 0x50, 0, 0xa0, 0, 0x60,
};

static bool cancel_second(void *ctx)
{
	unsigned int *calls = ctx;

	return ++*calls == 2;
}

static void check_loop(struct audio_reader *reader)
{
	struct audio_player p;
	struct audio_player_config config = {
		.output = audio_reader_get_info(reader)->pcm,
		.loop = true,
	};
	uint8_t block[4098];
	size_t frames;
	bool last;

	assert(!audio_player_render_init(&p, reader, &config) && p.direct);
	for (size_t len = 1; len <= 1024; ++len) {
		uint64_t first = p.rendered;

		block[0] = block[len * 4 + 1] = 0xef;
		assert(!audio_player_render(&p, block + 1, len, &frames, &last));
		assert(frames == len && !last && p.rendered == first + len);
		assert(p.loops == (p.rendered - 1) / 3);
		assert(block[0] == 0xef && block[len * 4 + 1] == 0xef);
		for (size_t i = 0; i < len; ++i) {
			assert(!memcmp(block + 1 + i * 4, wav + 44 + ((first + i) % 3) * 4, 4));
		}
	}
}

static void check_conversion(struct audio_reader *reader)
{
	struct audio_player p;
	uint8_t scratch[4], block[8];
	struct audio_player_config config = {
		.output = {.format = PCM_U8, .sample_rate = 8000, .channels = 1},
		.map = PCM_MAP_RIGHT,
		.scratch = scratch,
		.scratch_size = sizeof(scratch) - 1,
	};
	size_t frames;
	bool last;

	assert(!audio_reader_seek(reader, 0));
	assert(audio_player_render_init(&p, reader, &config) == -ENOBUFS);
	config.scratch_size++;
	assert(!audio_player_render_init(&p, reader, &config) && !p.direct);
	assert(!audio_player_render(&p, block, sizeof(block), &frames, &last));
	assert(last && frames == 3 && p.rendered == 3);
	assert(!memcmp(block, "\xc0\xd0\xe0\x80\x80\x80\x80\x80", sizeof(block)));
	assert(!audio_player_render(&p, block, sizeof(block), &frames, &last));
	assert(last && !frames && block[0] == 0xc0);
	assert(audio_player_seek(&p, 4) == -ERANGE);
	assert(!audio_player_seek(&p, 1));
	assert(!audio_player_render(&p, block, 2, &frames, &last));
	assert(last && frames == 2 && block[0] == 0xd0 && p.rendered == 5);

	unsigned int calls = 0;

	config.cancelled = cancel_second;
	config.ctx = &calls;
	config.loop = true;
	assert(!audio_player_render_init(&p, reader, &config));
	assert(audio_player_render(&p, block, sizeof(block), &frames, &last) == -ECANCELED);
	assert(!frames && !p.rendered && !last && calls == 2);
	assert(audio_player_render(&p, block, 1, &frames, &last) == -ECANCELED && calls == 2);
	assert(audio_player_seek(&p, 0) == -ECANCELED);
}

int main(void)
{
	struct audio_reader *reader;
	struct audio_player p;
	bool last;
	size_t frames;
	uint8_t block[12];

	assert(!audio_reader_open_memory(&reader, wav, sizeof(wav)));
	struct audio_player_config config = {.output = audio_reader_get_info(reader)->pcm};

	assert(audio_player_render_init(&p, NULL, &config) == -EINVAL);
	config.output.layout = PCM_PLANAR;
	assert(audio_player_render_init(&p, reader, &config) == -ENOTSUP);
	config.output.layout = PCM_INTERLEAVED;
	config.output.sample_rate++;
	assert(audio_player_render_init(&p, reader, &config) == -ENOTSUP);
	config.output.sample_rate--;
	assert(!audio_player_render_init(&p, reader, &config) && p.direct);
	assert(audio_player_render(&p, block, SIZE_MAX, &frames, &last) == -EINVAL && !frames);
	assert(audio_player_render(&p, block, 0, &frames, &last) == -EINVAL && !frames);
	assert(!audio_player_render(&p, block, 3, &frames, &last));
	assert(frames == 3 && last && !memcmp(block, wav + 44, sizeof(block)));
	assert(!audio_player_seek(&p, 0));
	check_loop(reader);
	check_conversion(reader);
	audio_reader_close(reader);
	puts("Audio player tests passed");
	return 0;
}
