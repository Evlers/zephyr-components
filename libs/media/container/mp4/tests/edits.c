/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Exercise edit-list parsing through the public, paged MP4 reader.
 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <zephyr/media/container/mp4.h>

struct source {
	FILE *file;
	uint64_t fail_at;
	bool injected;
};

static int read_at(void *ctx, uint64_t off, void *dst, size_t bytes)
{
	struct source *s = ctx;

	if (s->fail_at >= off && s->fail_at - off < bytes) {
		s->injected = true;
		return -EIO;
	}
	if (fseek(s->file, (long)off, SEEK_SET) || fread(dst, 1, bytes, s->file) != bytes) {
		return -EIO;
	}
	return 0;
}

int main(int argc, char **argv)
{
	static union mp4_workspace work;
	struct source src = {0};

	/* path, expected result, failure offset, start, media time, duration */
	assert(argc == 7);
	src.file = fopen(argv[1], "rb");
	src.fail_at = strtoull(argv[3], NULL, 10);
	assert(src.file && !fseek(src.file, 0, SEEK_END));
	long length = ftell(src.file);

	assert(length > 0);
	int rc = mp4_open(&work, read_at, &src, length);

	printf("mp4_open=%d injected=%d\n", rc, src.injected);
	fflush(stdout);
	assert(rc == atoi(argv[2]));
	assert(src.injected == (src.fail_at != UINT64_MAX));
	const struct mp4_track *t = mp4_track_get(&work, 0);

	if (rc > 0) {
		assert(t && t->movie_timescale == 1000 && t->timescale == 48000);
		assert(t->edit_start == strtoull(argv[4], NULL, 10));
		assert(t->edit_media_time == strtoll(argv[5], NULL, 10));
		assert(t->edit_duration == strtoull(argv[6], NULL, 10));
	} else {
		assert(!t);
	}
	fclose(src.file);
	return 0;
}
