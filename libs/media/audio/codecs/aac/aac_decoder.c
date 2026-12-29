/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Zephyr-facing wrapper around the vendored backspin AAC-LC decoder.
 */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/media/audio/codecs/aac.h>

#include "aac.h"

_Static_assert(sizeof(struct mpeg_aac_state) == sizeof(((struct aac_decoder *)0)->state),
	       "AAC state storage size mismatch");
_Static_assert(sizeof(struct mpeg_aac_scratch) == sizeof(((struct aac_decoder *)0)->scratch),
	       "AAC scratch storage size mismatch");
_Static_assert(_Alignof(struct aac_decoder) >= _Alignof(struct mpeg_aac_state),
	       "AAC decoder must align the persistent state");
_Static_assert(_Alignof(struct aac_decoder) >= _Alignof(struct mpeg_aac_scratch),
	       "AAC decoder must align the scratch space");
_Static_assert(offsetof(struct aac_decoder, state) % 8U == 0U, "AAC state alignment");
_Static_assert(offsetof(struct aac_decoder, scratch) % 8U == 0U, "AAC scratch alignment");

static const uint32_t aac_sample_rates[13] = {
	96000, 88200, 64000, 48000, 44100, 32000, 24000,
	22050, 16000, 12000, 11025, 8000,  7350,
};

static void aac_state(struct aac_decoder *dec, struct mpeg_aac_state **state,
		      struct mpeg_aac_scratch **scratch)
{
	*state = (struct mpeg_aac_state *)(void *)dec->state;
	*scratch = (struct mpeg_aac_scratch *)(void *)dec->scratch;
}

static bool get_bits(const uint8_t *data, size_t size, size_t *bit, unsigned int count,
		     uint32_t *value)
{
	uint32_t out = 0;

	if (size > SIZE_MAX / 8U || count > 24U) {
		return false;
	}
	size_t total_bits = size * 8U;

	if (*bit > total_bits || count > total_bits - *bit) {
		return false;
	}
	for (unsigned int i = 0; i < count; i++) {
		size_t pos = *bit + i;

		out = out << 1 | ((data[pos >> 3] >> (7U - (pos & 7U))) & 1U);
	}
	*bit += count;
	*value = out;
	return true;
}

static int check_sync_extension(const uint8_t *config, size_t size, size_t *bit)
{
	if (size > SIZE_MAX / 8U) {
		return -EBADMSG;
	}
	size_t total_bits = size * 8U;
	uint32_t sync_type;
	uint32_t ext_aot;
	uint32_t flag;

	if (total_bits - *bit < 11U) {
		return 0;
	}
	if (!get_bits(config, size, bit, 11U, &sync_type) || sync_type != 0x2b7U) {
		return 0;
	}
	if (total_bits - *bit < 5U) {
		return -EBADMSG;
	}
	if (!get_bits(config, size, bit, 5U, &ext_aot)) {
		return -EBADMSG;
	}
	if (ext_aot != 5U) {
		return 0;
	}
	if (total_bits - *bit < 1U) {
		return -EBADMSG;
	}
	if (!get_bits(config, size, bit, 1U, &flag)) {
		return -EBADMSG;
	}
	return flag != 0U ? -ENOTSUP : 0;
}

static int parse_audio_specific_config(const uint8_t *config, size_t size, uint8_t *sr_index,
				       uint32_t *channels, uint32_t *sample_rate)
{
	size_t bit = 0;
	uint32_t aot;
	uint32_t value;
	uint32_t idx;
	uint32_t ch;
	uint32_t flag;

	if (config == NULL || size == 0U) {
		return -EINVAL;
	}
	if (!get_bits(config, size, &bit, 5U, &aot)) {
		return -EBADMSG;
	}
	if (aot == 31U) {
		if (!get_bits(config, size, &bit, 6U, &value)) {
			return -EBADMSG;
		}
		aot = 32U + value;
	}
	if (aot != 2U) {
		return -ENOTSUP;
	}
	if (!get_bits(config, size, &bit, 4U, &idx)) {
		return -EBADMSG;
	}
	if (idx == 15U) {
		if (!get_bits(config, size, &bit, 24U, &value)) {
			return -EBADMSG;
		}
		for (idx = 0; idx < 13U; idx++) {
			if (aac_sample_rates[idx] == value) {
				break;
			}
		}
		if (idx == 13U) {
			return -ENOTSUP;
		}
	} else if (idx >= 13U) {
		return -ENOTSUP;
	}
	if (!get_bits(config, size, &bit, 4U, &ch)) {
		return -EBADMSG;
	}
	if (ch != 1U && ch != 2U) {
		return -ENOTSUP;
	}

	/* GASpecificConfig: require 1024-sample frames with no core coder. */
	for (unsigned int i = 0U; i < 3U; i++) {
		if (!get_bits(config, size, &bit, 1U, &flag)) {
			return -EBADMSG;
		}
		if (flag != 0U) {
			return -ENOTSUP;
		}
	}
	int ext = check_sync_extension(config, size, &bit);

	if (ext != 0) {
		return ext;
	}
	*sr_index = (uint8_t)idx;
	*channels = ch;
	*sample_rate = aac_sample_rates[idx];
	return 0;
}

int aac_decoder_init(struct aac_decoder *dec)
{
	struct mpeg_aac_state *state;
	struct mpeg_aac_scratch *scratch;

	if (dec == NULL) {
		return -EINVAL;
	}
	memset(dec, 0, sizeof(*dec));
	aac_state(dec, &state, &scratch);
	mpeg_aac_init(state);
	(void)scratch;
	return 0;
}

int aac_decoder_configure(struct aac_decoder *dec, const uint8_t *config, size_t config_size)
{
	struct mpeg_aac_state *state;
	struct mpeg_aac_scratch *scratch;
	uint8_t sr_index = 0;
	uint32_t channels = 0;
	uint32_t sample_rate = 0;
	int ret;

	if (dec == NULL) {
		return -EINVAL;
	}
	ret = parse_audio_specific_config(config, config_size, &sr_index, &channels, &sample_rate);
	if (ret != 0) {
		return ret;
	}
	aac_state(dec, &state, &scratch);
	mpeg_aac_init(state);
	(void)scratch;
	dec->sr_index = sr_index;
	dec->sample_rate = sample_rate;
	dec->channels = channels;
	dec->configured = 1U;
	return 0;
}

static int decode_frame(struct aac_decoder *dec, const uint8_t *data, size_t size,
			float *left, float *right, uint32_t *samples)
{
	struct mpeg_aac_state *state;
	struct mpeg_aac_scratch *scratch;
	struct mpeg_aac_frame_info info;
	uint32_t decoded;

	if (!samples) {
		return -EINVAL;
	}
	*samples = 0;
	if (!dec || !data || !size || size > UINT32_MAX) {
		return -EINVAL;
	}
	if (!dec->configured) {
		return -EIO;
	}
	aac_state(dec, &state, &scratch);
	if (left) {
		decoded = mpeg_aac_decode_raw_planar(state, scratch, data, size, dec->sr_index,
						     left, right, &info);
	} else {
		decoded = mpeg_aac_decode_raw_pcm24(state, scratch, data, size, dec->sr_index,
						    dec->pcm24, &info);
	}
	if (decoded != AAC_DECODER_FRAME_SAMPLES || info.status != MPEG_AAC_STATUS_OK ||
	    info.channels != dec->channels) {
		/* A rejected packet may already have updated overlap and PNS state. */
		mpeg_aac_init(state);
		return info.status == MPEG_AAC_STATUS_UNSUPPORTED ? -ENOTSUP : -EBADMSG;
	}
	*samples = decoded;
	return 0;
}

int aac_decoder_decode_planar(struct aac_decoder *dec, const uint8_t *data, size_t size,
			      float *left, float *right, uint32_t *samples)
{
	if (!left || left == right || (dec && dec->channels == 2 && !right)) {
		if (samples) {
			*samples = 0;
		}
		return -EINVAL;
	}
	return decode_frame(dec, data, size, left, right, samples);
}

int aac_decoder_decode_pcm24(struct aac_decoder *dec, const uint8_t *data, size_t size,
			     const uint8_t **pcm, uint32_t *samples)
{
	if (!pcm) {
		if (samples) {
			*samples = 0;
		}
		return -EINVAL;
	}
	*pcm = NULL;
	int rc = decode_frame(dec, data, size, NULL, NULL, samples);

	if (rc) {
		return rc;
	}
	/* The backend always packs two channels, duplicating mono. */
	if (dec->channels == 1) {
		for (size_t i = 1; i < AAC_DECODER_FRAME_SAMPLES; i++) {
			memcpy(dec->pcm24 + 3 * i, dec->pcm24 + 6 * i, 3);
		}
	}
	*pcm = dec->pcm24;
	return 0;
}

int aac_decoder_decode(struct aac_decoder *dec, const uint8_t *data, size_t size, int16_t *pcm,
		       uint32_t *samples)
{
	if (!pcm) {
		if (samples) {
			*samples = 0;
		}
		return -EINVAL;
	}
	int rc = decode_frame(dec, data, size, NULL, NULL, samples);

	if (rc) {
		return rc;
	}
	for (size_t i = 0; i < AAC_DECODER_FRAME_SAMPLES; i++) {
		const uint8_t *p = dec->pcm24 + i * 6U;
		uint16_t left = (uint16_t)p[1] | (uint16_t)p[2] << 8;

		if (dec->channels == 1U) {
			pcm[i] = (int16_t)left;
		} else {
			uint16_t right = (uint16_t)p[4] | (uint16_t)p[5] << 8;

			pcm[i * 2U] = (int16_t)left;
			pcm[i * 2U + 1U] = (int16_t)right;
		}
	}
	*samples = AAC_DECODER_FRAME_SAMPLES;
	return 0;
}
