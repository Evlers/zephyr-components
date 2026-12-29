/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/media/audio/reader.h>

/* Three stereo PCM16 frames. Keep the right channel distinct. */
static const uint8_t wav[] = {
	'R', 'I', 'F', 'F', 48, 0, 0, 0, 'W', 'A', 'V', 'E',
	'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
	0x40, 0x1f, 0, 0, 0, 0x7d, 0, 0, 4, 0, 16, 0,
	'd', 'a', 't', 'a', 12, 0, 0, 0,
	1, 0, 0, 2, 3, 0, 0, 4, 5, 0, 0, 6,
};

static int read_at(void *ctx, uint64_t offset, void *dst, size_t bytes)
{
	int error = *(int *)ctx;

	assert(offset <= sizeof(wav) && bytes <= sizeof(wav) - offset);
	if (!error) {
		memcpy(dst, wav + offset, bytes);
	}
	return error;
}

int main(void)
{
	struct audio_reader *a;
	struct audio_reader *b;
	uint8_t dst[17];
	size_t frames;
	int error = 0;

	assert(audio_reader_open_memory(&a, NULL, 0) == -EINVAL && !a);
	assert(audio_reader_open_memory(&a, wav, sizeof(wav) - 1) < 0 && !a);
	assert(audio_reader_open_memory(&a, "fLaC", 4) == -ENOTSUP && !a);
	assert(audio_reader_open_memory(&a, wav, sizeof(wav)) == 0);
	assert(audio_reader_open(&b, read_at, &error, sizeof(wav)) == 0);
	const struct audio_reader_info *info = audio_reader_get_info(a);

	assert(info->format == AUDIO_READER_WAV && info->seekable);
	assert(info->pcm.channels == 2 && info->pcm.sample_rate == 8000);
	assert(pcm_frame_bytes(&info->pcm) == 4 && info->total_frames == 3);
	assert(audio_reader_read(a, dst, SIZE_MAX, &frames) == -EINVAL && !frames);
	assert(audio_reader_read(a, dst, 0, &frames) == -EINVAL && !frames);
	assert(audio_reader_read(a, dst + 1, 1, &frames) == 0 && frames == 1);
	assert(!memcmp(dst + 1, wav + 44, 4));
	assert(audio_reader_seek(a, 4) == -ERANGE && audio_reader_tell(a) == 1);
	assert(audio_reader_tell(b) == 0 && !audio_reader_eof(b));
	assert(audio_reader_read(a, dst, 2, &frames) == 0 && frames == 2);
	assert(!memcmp(dst, wav + 48, 8) && audio_reader_eof(a));
	assert(audio_reader_read(a, dst, 1, &frames) == 0 && !frames);
	assert(audio_reader_seek(a, 1) == 0 && !audio_reader_eof(a));
	memset(dst, 0xa5, sizeof(dst));
	assert(audio_reader_read(a, dst, 4, &frames) == 0 && frames == 2);
	assert(dst[8] == 0xa5 && !memcmp(dst, wav + 48, 8));
	assert(audio_reader_seek(a, 0) == 0 && audio_reader_tell(a) == 0);
	assert(audio_reader_seek(a, 3) == 0 && audio_reader_eof(a));
	audio_reader_close(a);

	assert(audio_reader_read(b, dst, 1, &frames) == 0 && frames == 1);
	error = -ECANCELED;
	assert(audio_reader_read(b, dst, 1, &frames) == error && !frames);
	error = 0;
	assert(audio_reader_seek(b, 0) == -ECANCELED);
	assert(audio_reader_read(b, dst, 1, &frames) == -ECANCELED && !frames);
	assert(audio_reader_tell(b) == 1);
	audio_reader_close(b);
	error = 1;
	assert(audio_reader_open(&b, read_at, &error, sizeof(wav)) == -EIO && !b);
	audio_reader_close(b);
	puts("Audio reader tests passed");
	return 0;
}
