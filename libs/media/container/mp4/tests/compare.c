/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Host comparison of paged and eager MP4 sample tables.
 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/media/container/mp4.h>

/* Use the upstream eager path as an independent sample-table oracle. */
#define MP4D_open            ref_open
#define MP4D_close           ref_close
#define MP4D_read_sps        ref_sps
#define MP4D_read_pps        ref_pps
#define MP4D_64BIT_SUPPORTED 1
#define MINIMP4_IMPLEMENTATION
#include "minimp4.h"

struct input {
	uint8_t *data;
	size_t size;
	bool fail;
};

static union mp4_workspace work;

static int load(void *ctx, uint64_t offset, void *dst, size_t bytes)
{
	struct input *in = ctx;

	if (in->fail || offset > in->size || bytes > in->size - offset) {
		return -EIO;
	}
	memcpy(dst, in->data + offset, bytes);
	return 0;
}

static int reference_read(int64_t offset, void *dst, size_t bytes, void *ctx)
{
	return load(ctx, offset, dst, bytes);
}

static void compare_track(MP4D_demux_t *ref, unsigned int id)
{
	const struct mp4_track *track = mp4_track_get(&work, id);
	struct mp4_sample sample;
	uint32_t sync = 0;
	unsigned int size, dts, pts, duration;
	int key;

	assert(track && track->samples == ref->track[id].sample_count);
	assert(track->timescale == ref->track[id].timescale);
	for (uint32_t i = 0; i < track->samples; ++i) {
		uint64_t offset = MP4D_frame_offset(ref, id, i, &size, &dts, &pts, &duration, &key);
		assert(!mp4_sample_get(&work, id, i, &sample));
		assert(sample.offset == offset && sample.size == size);
		/* Without stss every sample is a random access point. */
		if (!ref->track[id].syncsamples) {
			key = 1;
		}
		assert(sample.sync == (key != 0));
		/* The eager API reports only the low 32 bits of each timestamp. */
		assert((uint32_t)sample.dts == dts && (uint32_t)sample.pts == pts);
		assert(sample.duration == duration);
		if (key) {
			sync = i;
		}
		if (i % 257 == 0) {
			uint32_t result;
			assert(!mp4_seek_sync(&work, id, sample.dts, &result));
			assert(result == sync);
		}
	}
	assert(mp4_sample_get(&work, id, track->samples, &sample) == -ERANGE);
	for (uint32_t j = 0; j < 47; ++j) {
		uint32_t i = ((uint64_t)track->samples * (46 - j)) / 47;
		uint64_t offset = MP4D_frame_offset(ref, id, i, &size, &dts, &pts, &duration, &key);
		assert(!mp4_sample_get(&work, id, i, &sample));
		assert(sample.offset == offset && sample.size == size &&
		       (uint32_t)sample.pts == pts);
	}
	printf(" track%u=%u", id, track->samples);
}

static void compare_file(const char *path)
{
	struct input in = {0};
	MP4D_demux_t ref;
	FILE *f = fopen(path, "rb");
	assert(f && !fseek(f, 0, SEEK_END));
	long length = ftell(f);
	assert(length > 0);
	in.size = length;
	in.data = malloc(in.size);
	rewind(f);
	assert(in.data && fread(in.data, 1, in.size, f) == in.size);
	fclose(f);

	in.fail = true;
	assert(mp4_open(&work, load, &in, in.size) == -EIO);
	in.fail = false;
	assert(mp4_open(&work, load, &in, in.size - 1) < 0);
	assert(ref_open(&ref, reference_read, &in, in.size));
	assert(mp4_open(&work, load, &in, in.size) == (int)ref.track_count);
	printf("%s open_pages=%u", path, mp4_page_reads(&work));
	for (unsigned int i = 0; i < ref.track_count; ++i) {
		compare_track(&ref, i);
	}
	puts(" OK");
	ref_close(&ref);
	free(in.data);
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		return EXIT_FAILURE;
	}
	for (int i = 1; i < argc; ++i) {
		compare_file(argv[i]);
	}
	return EXIT_SUCCESS;
}
