/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <stdbool.h>
#include <string.h>
#include <zephyr/media/audio/codecs/wav.h>

static uint16_t le16(const uint8_t *p)
{
	return p[0] | (uint16_t)p[1] << 8;
}

static uint32_t le32(const uint8_t *p)
{
	return le16(p) | (uint32_t)le16(p + 2) << 16;
}

static int parse_format(struct wav_info *info, const uint8_t *p, uint32_t size)
{
	static const uint8_t guid_tail[] = {
		0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71,
	};
	struct pcm_stream_format *fmt = &info->pcm;
	uint16_t code = le16(p);
	uint16_t bits = le16(p + 14);
	uint16_t valid = bits;

	fmt->channels = le16(p + 2);
	fmt->sample_rate = le32(p + 4);
	info->block_align = le16(p + 12);
	if (code == 0xfffe) {
		if (size < 40 || le16(p + 16) < 22 || le16(p + 16) > size - 18) {
			return -EBADMSG;
		}
		if (memcmp(p + 26, guid_tail, sizeof(guid_tail))) {
			return -ENOTSUP;
		}
		code = le16(p + 24);
		valid = le16(p + 18);
		fmt->channel_mask = le32(p + 20);
	}
	if (code == 1) {
		switch (bits) {
		case 8:
			fmt->format = PCM_U8;
			break;
		case 16:
			fmt->format = PCM_S16_LE;
			break;
		case 24:
			fmt->format = PCM_S24_3LE;
			break;
		case 32:
			fmt->format = PCM_S32_LE;
			break;
		default:
			return -ENOTSUP;
		}
	} else if (code == 3 && (bits == 32 || bits == 64)) {
		fmt->format = bits == 32 ? PCM_F32_LE : PCM_F64_LE;
	} else {
		return -ENOTSUP;
	}
	if (!valid || valid > bits) {
		return -EBADMSG;
	}
	fmt->valid_bits = valid;
	if (!info->block_align || pcm_frame_bytes(fmt) != info->block_align ||
	    (uint64_t)fmt->sample_rate * info->block_align != le32(p + 8)) {
		return -EBADMSG;
	}
	return 0;
}

int wav_parse(struct wav_info *info, wav_read_at_t read_at, void *ctx, uint64_t size)
{
	struct wav_info result = {0};
	uint8_t buf[40];
	uint64_t pos = 12;
	bool have_fmt = false, have_data = false;

	if (!info || !read_at) {
		return -EINVAL;
	}
	if (size < pos) {
		return -EIO;
	}
	int rc = read_at(ctx, 0, buf, pos);

	if (rc) {
		return rc;
	}
	if (!memcmp(buf, "RF64", 4) || !memcmp(buf, "RIFX", 4)) {
		return -ENOTSUP;
	}
	if (memcmp(buf, "RIFF", 4) || memcmp(buf + 8, "WAVE", 4)) {
		return -EINVAL;
	}
	uint32_t riff = le32(buf + 4);

	if (riff != UINT32_MAX) {
		if (riff < 4) {
			return -EBADMSG;
		}
		if ((uint64_t)riff + 8 > size) {
			return -EIO;
		}
		size = (uint64_t)riff + 8;
	}
	while (size - pos >= 8 && !(have_fmt && have_data)) {
		rc = read_at(ctx, pos, buf, 8);
		if (rc) {
			return rc;
		}
		pos += 8;
		uint32_t chunk = le32(buf + 4);
		bool data = !memcmp(buf, "data", 4);
		uint64_t bytes = data && chunk == UINT32_MAX ? size - pos : chunk;

		if (bytes > size - pos) {
			return -EIO;
		}
		if (!memcmp(buf, "fmt ", 4)) {
			if (have_fmt || bytes < 16) {
				return -EBADMSG;
			}
			rc = read_at(ctx, pos, buf,
				     bytes < sizeof(buf) ? (size_t)bytes : sizeof(buf));
			if (rc) {
				return rc;
			}
			rc = parse_format(&result, buf, chunk);
			if (rc) {
				return rc;
			}
			have_fmt = true;
		} else if (data) {
			if (have_data) {
				return -EBADMSG;
			}
			result.data_offset = pos;
			result.data_size = bytes;
			have_data = true;
		}
		pos += bytes;
		if (pos < size && (bytes & 1U)) {
			pos++;
		}
	}
	if (!have_fmt || !have_data || result.data_size % result.block_align) {
		return -EBADMSG;
	}
	if (!result.data_size) {
		return -ENODATA;
	}
	*info = result;
	return 0;
}
