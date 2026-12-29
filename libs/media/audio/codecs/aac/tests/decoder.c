/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Host checks for AAC-LC configuration, PCM output and stream recovery.
 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/media/audio/codecs/aac.h>

_Static_assert(_Alignof(struct aac_decoder) >= 8, "Decoder alignment");
_Static_assert(offsetof(struct aac_decoder, state) % 8 == 0, "State alignment");
_Static_assert(offsetof(struct aac_decoder, scratch) % 8 == 0, "Scratch alignment");

static struct aac_decoder dec[2];
static const uint8_t mono[] = {0x12, 0x08};   /* 44100 Hz */
static const uint8_t stereo[] = {0x11, 0x90}; /* 48000 Hz */

static void check_config(void)
{
	static const uint32_t rates[] = {
		96000, 88200, 64000, 48000, 44100, 32000, 24000,
		22050, 16000, 12000, 11025, 8000,  7350,
	};
	static const struct {
		uint8_t bytes[5];
		size_t len;
		int error;
	} bad[] = {
		{{0x12}, 1, -EBADMSG},
		{{0x17, 0x80}, 2, -EBADMSG},
		{{0x17, 0x80, 0, 0x02, 0x10}, 5, -ENOTSUP},
		{{0x16, 0x90}, 2, -ENOTSUP}, /* Reserved rate */
		{{0x12, 0x00}, 2, -ENOTSUP}, /* Program config element */
		{{0x12, 0x30}, 2, -ENOTSUP}, /* Six channels */
		{{0x12, 0x14}, 2, -ENOTSUP}, /* 960 samples */
		{{0x29, 0x90}, 2, -ENOTSUP}, /* Explicit HE-AAC */
		{{0x11, 0x90, 0x56, 0xe5}, 4, -EBADMSG},
		{{0x11, 0x90, 0x56, 0xe5, 0x80}, 5, -ENOTSUP}, /* SBR */
	};
	const uint8_t lc[] = {0x11, 0x90, 0x56, 0xe5, 0};
	struct aac_decoder *d = &dec[0];

	assert(!aac_decoder_init(d));
	assert(!aac_decoder_sample_rate(d) && !aac_decoder_channels(d));
	for (size_t i = 0; i < sizeof(rates) / sizeof(rates[0]); ++i) {
		uint32_t hz = rates[i];
		uint8_t indexed[] = {0x10 | (i >> 1), ((i & 1) << 7) | 0x08};
		uint8_t explicit_rate[] = {0x17, 0x80 | (hz >> 17), hz >> 9, hz >> 1,
					   ((hz & 1) << 7) | 0x10};

		assert(!aac_decoder_configure(d, indexed, sizeof(indexed)));
		assert(aac_decoder_sample_rate(d) == hz && aac_decoder_channels(d) == 1);
		assert(!aac_decoder_configure(d, explicit_rate, sizeof(explicit_rate)));
		assert(aac_decoder_sample_rate(d) == hz && aac_decoder_channels(d) == 2);
	}
	assert(!aac_decoder_configure(d, lc, sizeof(lc)));
	assert(aac_decoder_configure(d, lc, SIZE_MAX) == -EBADMSG);
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
		assert(aac_decoder_configure(d, bad[i].bytes, bad[i].len) == bad[i].error);
		assert(aac_decoder_sample_rate(d) == 48000 && aac_decoder_channels(d) == 2);
	}
	puts("AAC configuration: 13 indexed and explicit rates, invalid ASC and SBR passed");
}

struct packet {
	uint8_t bytes[8192];
	size_t size;
};

/* The generated ADTS fixtures have one raw access unit per frame, without CRC. */
static int next_packet(FILE *file, struct packet *p)
{
	uint8_t h[7];
	size_t n = fread(h, 1, sizeof(h), file);

	if (!n && feof(file)) {
		return 0;
	}
	assert(n == sizeof(h) && h[0] == 0xff && (h[1] & 0xf7) == 0xf1 && !(h[6] & 3));
	size_t len = ((h[3] & 3) << 11) | (h[4] << 3) | (h[5] >> 5);

	assert(len > sizeof(h) && len - sizeof(h) <= sizeof(p->bytes));
	p->size = len - sizeof(h);
	assert(fread(p->bytes, 1, p->size, file) == p->size);
	return 1;
}

static void check_recovery(const struct packet *good, const struct packet *wrong)
{
	int16_t pcm[AAC_DECODER_PCM16_SAMPLES], fresh[AAC_DECODER_PCM16_SAMPLES];
	uint32_t samples = 1;
	struct aac_decoder *d = &dec[0];

	assert(!aac_decoder_init(d));
	assert(aac_decoder_decode(d, good->bytes, good->size, pcm, &samples) == -EIO);
	assert(samples == 0);
	assert(!aac_decoder_configure(d, stereo, sizeof(stereo)));
	assert(!aac_decoder_decode(d, good->bytes, good->size, fresh, &samples));
	assert(samples == AAC_DECODER_FRAME_SAMPLES);
	for (int i = 0; i < 2; ++i) {
		const uint8_t *data = i ? good->bytes : wrong->bytes;
		size_t size = i ? 1 : wrong->size;

		memset(pcm, 0x55, sizeof(pcm));
		assert(aac_decoder_decode(d, data, size, pcm, &samples) == -EBADMSG);
		assert(!samples && aac_decoder_channels(d) == 2 &&
		       aac_decoder_sample_rate(d) == 48000);
		for (size_t k = 0; k < AAC_DECODER_PCM16_SAMPLES; ++k) {
			assert(pcm[k] == 0x5555);
		}
		assert(!aac_decoder_decode(d, good->bytes, good->size, pcm, &samples));
		assert(samples == AAC_DECODER_FRAME_SAMPLES && !memcmp(fresh, pcm, sizeof(pcm)));
	}
	puts("AAC recovery: mismatched channels and truncated AU match a fresh decoder");
}

static void check_precision(const struct packet *p, unsigned channels)
{
	static struct aac_decoder d;
	const uint8_t *asc = channels == 1 ? mono : stereo;
	const uint8_t *packed;
	int16_t pcm[AAC_DECODER_PCM16_SAMPLES];
	float left[1024], right[1024];
	uint32_t n;

	assert(!aac_decoder_init(&d));
	assert(!aac_decoder_configure(&d, asc, 2));
	assert(!aac_decoder_decode(&d, p->bytes, p->size, pcm, &n));
	assert(!aac_decoder_configure(&d, asc, 2));
	assert(!aac_decoder_decode_planar(&d, p->bytes, p->size, left, right, &n));
	assert(n == 1024);
	assert(!aac_decoder_configure(&d, asc, 2));
	assert(!aac_decoder_decode_pcm24(&d, p->bytes, p->size, &packed, &n));
	assert(n == 1024);
	unsigned low = 0;

	for (unsigned i = 0; i < n * channels; i++) {
		float x = (i % channels ? right : left)[i / channels];
		int32_t expected = x >= 1 ? 8388607 : (x <= -1 ? -8388608 : (int32_t)(x * 8388608));
		const uint8_t *b = packed + i * 3;
		uint32_t actual = b[0] | b[1] << 8 | b[2] << 16;

		assert(actual == ((uint32_t)expected & 0xffffff));
		assert((uint16_t)pcm[i] == actual >> 8);
		low |= b[0];
	}
	assert(low);
	assert(aac_decoder_decode_pcm24(&d, p->bytes, 1, &packed, &n) == -EBADMSG);
	assert(!packed && !n);
	assert(aac_decoder_decode_planar(&d, p->bytes, p->size, left, left, &n) == -EINVAL);
	assert(!n);
}

int main(int argc, char **argv)
{
	struct packet pkt[2], saved[2];
	FILE *adts[2], *ref[2];
	double signal[2] = {0}, noise[2] = {0};
	unsigned int frames[2] = {0};
	int16_t pcm[AAC_DECODER_PCM16_SAMPLES];

	assert(argc == 5);
	check_config();
	for (int i = 0; i < 2; ++i) {
		adts[i] = fopen(argv[1 + i * 2], "rb");
		ref[i] = fopen(argv[2 + i * 2], "rb");
		assert(adts[i] && ref[i]);
		assert(!aac_decoder_init(&dec[i]));
		assert(!aac_decoder_configure(&dec[i], i ? stereo : mono, 2));
	}
	/* Interleave streams so a shared overlap buffer cannot pass this comparison. */
	for (;;) {
		int active = 0;

		for (int i = 0; i < 2; ++i) {
			uint32_t samples;
			uint8_t bytes[2 * AAC_DECODER_PCM16_SAMPLES];

			if (!next_packet(adts[i], &pkt[i])) {
				continue;
			}
			active++;
			if (++frames[i] == 3) {
				saved[i] = pkt[i];
			}
			assert(!aac_decoder_decode(&dec[i], pkt[i].bytes, pkt[i].size, pcm,
						   &samples));
			assert(samples == AAC_DECODER_FRAME_SAMPLES);
			size_t n = samples * (i + 1);

			assert(fread(bytes, 2, n, ref[i]) == n);
			for (size_t k = 0; k < n; ++k) {
				int16_t want = (int16_t)(bytes[2 * k] | (bytes[2 * k + 1] << 8));
				double diff = (double)pcm[k] - want;

				signal[i] += (double)want * want;
				noise[i] += diff * diff;
			}
		}
		if (!active) {
			break;
		}
	}
	for (int i = 0; i < 2; ++i) {
		assert(frames[i] >= 3 && fgetc(ref[i]) == EOF && feof(ref[i]));
		printf("AAC %dch frames=%u signal=%.0f squared_error=%.0f\n", i + 1, frames[i],
		       signal[i], noise[i]);
		assert(signal[i] > 10000.0 * noise[i]); /* SNR > 40 dB */
		fclose(adts[i]);
		fclose(ref[i]);
	}
	check_recovery(&saved[1], &saved[0]);
	check_precision(&saved[0], 1);
	check_precision(&saved[1], 2);
	return 0;
}
