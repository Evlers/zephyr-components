/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <zephyr/media/audio/codecs/wav.h>

static uint8_t file[512];
static size_t used;

static int read_at(void *ctx, uint64_t pos, void *dst, size_t bytes)
{
	assert(pos <= used && bytes <= used - pos);
	if (ctx && pos == 20) {
		return -EAGAIN;
	}
	memcpy(dst, file + pos, bytes);
	return 0;
}

static void put(size_t pos, uint32_t value)
{
	for (int i = 0; i < 4; i++) {
		file[pos + i] = value >> (8 * i);
	}
}

static void make(unsigned tag, unsigned bits, unsigned valid, unsigned channels)
{
	unsigned stride = channels * bits / 8;
	bool ext = valid != 0;
	size_t pos = ext ? 60 : 36;

	memset(file, 0, sizeof(file));
	used = pos + 8 + stride * 3;
	memcpy(file, "RIFF", 4);
	put(4, used - 8);
	memcpy(file + 8, "WAVEfmt ", 8);
	put(16, ext ? 40 : 16);
	put(20, (ext ? 65534 : tag) | (channels << 16));
	put(24, 48000);
	put(28, 48000 * stride);
	put(32, stride | (bits << 16));
	if (ext) {
		put(36, 22 | (valid << 16));
		put(40, (1U << channels) - 1);
		put(44, tag);
		memcpy(file + 48, (uint8_t[]){0, 0, 16, 0, 128, 0, 0, 170, 0, 56, 155, 113}, 12);
	}
	memcpy(file + pos, "data", 4);
	put(pos + 4, stride * 3);
}

int main(void)
{
	struct wav_info i;
	const unsigned widths[] = {8, 16, 24, 32, 32, 64};
	const enum pcm_format formats[] = {PCM_U8,     PCM_S16_LE, PCM_S24_3LE,
					   PCM_S32_LE, PCM_F32_LE, PCM_F64_LE};

	for (unsigned n = 0; n < 6; n++) {
		for (unsigned ext = 0; ext < 2; ext++) {
			make(n < 4 ? 1 : 3, widths[n], ext ? widths[n] : 0, 2);
			assert(!wav_parse(&i, read_at, NULL, used));
			assert(i.pcm.format == formats[n] && i.data_size == i.block_align * 3U);
			assert(i.data_offset == (ext ? 68 : 44));
		}
	}
	make(1, 32, 20, 6);
	assert(!wav_parse(&i, read_at, NULL, used));
	assert(i.pcm.channel_mask == 63 && i.pcm.valid_bits == 20 && i.block_align == 24);
	assert(wav_parse(&i, read_at, &i, used) == -EAGAIN);
	for (size_t n = 0; n < used; n++) {
		assert(wav_parse(&i, read_at, NULL, n) < 0);
	}
	file[59] ^= 1;
	assert(wav_parse(&i, read_at, NULL, used) == -ENOTSUP);
	make(1, 24, 25, 2);
	assert(wav_parse(&i, read_at, NULL, used) == -EBADMSG);
	make(1, 24, 20, 2);
	file[36] = 21;
	assert(wav_parse(&i, read_at, NULL, used) == -EBADMSG);
	make(1, 24, 20, 2);
	file[40] = 1;
	assert(wav_parse(&i, read_at, NULL, used) == -EBADMSG);
	make(6, 8, 0, 1);
	assert(wav_parse(&i, read_at, NULL, used) == -ENOTSUP);
	make(1, 16, 0, 2);
	file[32] = 2;
	assert(wav_parse(&i, read_at, NULL, used) == -EBADMSG);
	make(1, 16, 0, 2);
	put(40, 11);
	assert(wav_parse(&i, read_at, NULL, used) == -EBADMSG);
	put(40, 0);
	assert(wav_parse(&i, read_at, NULL, used) == -ENODATA);
	put(4, UINT32_MAX);
	put(40, UINT32_MAX);
	assert(!wav_parse(&i, read_at, NULL, used));
	memmove(file + 212, file + 12, used - 12);
	used += 200;
	for (unsigned n = 12; n < 212; n += 10) {
		memcpy(file + n, "JUNK", 4);
		put(n + 4, 1);
	}
	assert(!wav_parse(&i, read_at, NULL, used));
	assert(i.data_offset == 244 && i.data_size == 12);
	puts("WAV: PCM/float, extensible, multichannel, odd chunks and malformed input passed");
	return 0;
}
