/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#undef NDEBUG
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <FLAC/stream_decoder.h>
#include <zephyr/media/audio/codecs/flac.h>

struct input {
	uint8_t *data;
	size_t size;
	unsigned int reads;
	unsigned int fail;
};

static int read_at(void *ctx, uint64_t offset, void *dst, size_t bytes)
{
	struct input *in = ctx;

	assert(offset <= in->size && bytes <= in->size - offset);
	if (++in->reads == in->fail) {
		return -EIO;
	}
	memcpy(dst, in->data + offset, bytes);
	return 0;
}

static struct input load(const char *path)
{
	FILE *file = fopen(path, "rb");

	assert(file && !fseek(file, 0, SEEK_END));
	long length = ftell(file);

	assert(length > 0);
	rewind(file);
	struct input in = {.size = (size_t)length, .data = malloc(length)};

	assert(in.data && fread(in.data, 1, in.size, file) == in.size);
	assert(!fclose(file));
	return in;
}

static int decode(struct input *input, bool md5, const struct input *ref,
		  unsigned int bits, unsigned int channels)
{
	struct flac_info info;
	struct flac_reader *reader;
	uint64_t total = 0;
	size_t frames;
	const int32_t *pcm;

	input->reads = 0;
	int rc = flac_reader_open(&reader, read_at, input, input->size, md5, &info);

	if (rc) {
		assert(!reader);
		return rc;
	}
	if (ref) {
		assert(info.sample_rate == 48000 && info.channels == channels);
		assert(info.bits_per_sample == bits);
	}
	for (;;) {
		rc = flac_reader_next(reader, &pcm, &frames);
		if (rc || !frames) {
			assert(!pcm && !frames);
			assert(flac_reader_next(reader, &pcm, &frames) == rc);
			break;
		}
		assert(pcm);
		if (ref) {
			size_t bytes = bits / 8;

			assert((total + frames) * channels * bytes <= ref->size);
			for (size_t i = 0; i < frames * channels; ++i) {
				size_t at = (total * channels + i) * bytes;
				uint32_t value = 0;

				for (size_t j = 0; j < bytes; ++j) {
					value |= (uint32_t)ref->data[at + j] << (8 * j);
				}
				uint32_t sign = 1U << (bits - 1);

				assert((uint32_t)pcm[i] == ((value ^ sign) - sign));
			}
		}
		total += frames;
	}
	if (!rc && ref) {
		assert(total * channels * (bits / 8) == ref->size);
	}
	flac_reader_close(reader);
	return rc;
}

int main(int argc, char **argv)
{
	assert(argc == 2 || argc == 5);
	assert(FLAC_API_SUPPORTS_OGG_FLAC == 0);
	struct input src = load(argv[1]);

	if (argc == 2) {
		printf("%d\n", decode(&src, true, NULL, 0, 0));
		free(src.data);
		return 0;
	}

	struct input ref = load(argv[2]);
	unsigned int bits = atoi(argv[3]);
	unsigned int channels = atoi(argv[4]);
	struct flac_info info;
	struct flac_reader *held = NULL;

	assert(!flac_reader_open(&held, read_at, &src, src.size, true, &info));
	assert(!decode(&src, true, &ref, bits, channels));
	unsigned int reads = src.reads;

	flac_reader_close(held);
	flac_reader_close(NULL);
	assert(flac_reader_open(NULL, read_at, &src, src.size, true, &info) == -EINVAL);
	assert(flac_reader_next(NULL, NULL, NULL) == -EINVAL);
	for (unsigned int i = 1; i <= reads; ++i) {
		src.fail = i;
		assert(decode(&src, true, NULL, 0, 0) == -EIO);
	}
	src.fail = 0;
	src.data[26] ^= 1;
	assert(decode(&src, true, NULL, 0, 0) == -EBADMSG);
	assert(!decode(&src, false, &ref, bits, channels));
	src.data[26] ^= 1;
	src.data[src.size - 1] ^= 1;
	assert(decode(&src, false, NULL, 0, 0) == -EBADMSG);
	src.data[src.size - 1] ^= 1;
	src.size--;
	assert(decode(&src, false, NULL, 0, 0) == -EBADMSG);
	src.size++;
	/* Total sample count and MD5 may both be unknown. */
	src.data[21] &= 0xf0;
	memset(src.data + 22, 0, 20);
	assert(!decode(&src, true, &ref, bits, channels));
	src.size--;
	assert(decode(&src, false, NULL, 0, 0) == -EBADMSG);
	free(src.data);
	free(ref.data);
	return 0;
}
