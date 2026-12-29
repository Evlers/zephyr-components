/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Exercise the C interface with different input and PCM boundaries.
 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/media/audio/codecs/mp3.h>

struct reader {
	struct mp3_decoder decoder;
	size_t pos;
	size_t produced;
	unsigned int announcements;
};

static struct reader readers[2];
static uint8_t input[512 * 1024];
static int16_t output[2][512 * 1024];

static int step(struct reader *r, size_t length, size_t chunk, size_t capacity,
		int16_t *dest, unsigned int rate, unsigned int channels)
{
	int16_t pcm[MP3_PCM_CAPACITY + 1];
	struct mp3_result result;
	size_t n = length - r->pos;

	if (n > chunk) {
		n = chunk;
	}
	pcm[capacity] = 12345;
	int rc = mp3_decoder_decode(&r->decoder, n ? input + r->pos : NULL, n,
				    pcm, capacity, &result);

	assert(pcm[capacity] == 12345 && result.consumed <= n && result.samples <= capacity);
	if (rc < 0) {
		return rc;
	}
	assert(rc == 0 || rc == 1);
	assert(result.consumed || result.samples || rc == 1);
	if (rc == 1) {
		assert(++r->announcements == 1 && !result.samples);
	}
	if (r->announcements) {
		assert(result.channels == channels && result.sample_rate == rate);
		assert(result.samples % channels == 0);
	}
	assert(r->produced + result.samples <= sizeof(output[0]) / sizeof(int16_t));
	memcpy(dest + r->produced, pcm, result.samples * sizeof(int16_t));
	r->pos += result.consumed;
	r->produced += result.samples;
	return 0;
}

static void reset(struct reader *r)
{
	r->pos = r->produced = r->announcements = 0;
	assert(mp3_decoder_init(&r->decoder) == 0);
}

int main(int argc, char **argv)
{
	assert(argc == 6);
	FILE *in = fopen(argv[1], "rb");

	assert(in);
	size_t length = fread(input, 1, sizeof(input), in);

	assert(feof(in));
	fclose(in);
	unsigned int rate = atoi(argv[3]);
	unsigned int channels = atoi(argv[4]);
	int expected = atoi(argv[5]);
	int16_t pcm[2];
	struct mp3_result result;
	struct mp3_decoder *d = &readers[0].decoder;

	assert(mp3_decoder_init(NULL) == -EINVAL);
	assert(mp3_decoder_init(d) == 0);
	assert(mp3_decoder_decode(d, NULL, 1, pcm, 2, &result) == -EINVAL);
	assert(mp3_decoder_decode(d, input, length, pcm, 1, &result) == -ENOSPC);
	assert(mp3_decoder_decode(d, input, length, NULL, 2, &result) == -EINVAL);
	for (int round = 0; round < 2; ++round) {
		int rc[2] = {0};

		reset(&readers[0]);
		reset(&readers[1]);
		for (size_t guard = 0; !rc[0] || !rc[1]; guard++) {
			assert(guard < 2000000);
			for (int i = 0; i < 2; i++) {
				if (!rc[i]) {
					rc[i] = step(&readers[i], length, i ? (round ? 13 : 1) : 4096,
						     i ? (round ? 2 : 71) : MP3_PCM_CAPACITY,
						     output[i], rate, channels);
				}
			}
		}
		for (int i = 0; i < 2; i++) {
			if (rc[i] != expected) {
				fprintf(stderr, "%s round=%d reader=%d pos=%zu rc=%d expected=%d\n",
					argv[1], round, i, readers[i].pos, rc[i], expected);
				return 1;
			}
		}
		if (expected == -ENODATA) {
			assert(readers[0].pos == length && readers[1].pos == length);
			assert(readers[0].produced && readers[0].produced == readers[1].produced);
			assert(!memcmp(output[0], output[1], readers[0].produced * sizeof(int16_t)));
		}
	}
	FILE *out = fopen(argv[2], "wb");

	assert(out);
	assert(fwrite(output[0], sizeof(int16_t), readers[0].produced, out) == readers[0].produced);
	assert(fclose(out) == 0);
	return 0;
}
