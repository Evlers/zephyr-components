/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * C interface to the fixed-point micro-mp3 stream decoder.
 */

#include <errno.h>
#include <zephyr/media/audio/codecs/mp3.h>

#include "vendor/micro-mp3/include/micro_mp3/mp3_decoder.h"
#include "vendor/micro-mp3/src/opencore-mp3dec/s_tmp3dec_file.h"

namespace {
struct Stream {
	tmp3dec_file core;
	uint8_t input[micro_mp3::MP3_INPUT_BUFFER_SIZE];
	micro_mp3::Mp3Decoder decoder;

	Stream() : core{}, input{}, decoder(&core, input) {}

	/* Zephyr's minimal C++ runtime has no global placement new. */
	static void *operator new(size_t, void *address) noexcept
	{
		return address;
	}
};

static_assert(sizeof(Stream) <= sizeof(mp3_decoder::storage), "Increase MP3 storage");
static_assert(alignof(Stream) <= alignof(mp3_decoder), "Insufficient MP3 alignment");
} /* namespace */

int mp3_decoder_init(struct mp3_decoder *decoder)
{
	if (!decoder) {
		return -EINVAL;
	}
	new (decoder->storage.bytes) Stream();
	return 0;
}

int mp3_decoder_decode(struct mp3_decoder *decoder, const uint8_t *data, size_t size,
		       int16_t *pcm, size_t capacity, struct mp3_result *result)
{
	if (!decoder || !result || !pcm || (!data && size) ||
	    reinterpret_cast<uintptr_t>(pcm) % alignof(int16_t)) {
		return -EINVAL;
	}
	*result = {};
	if (capacity < 2) {
		return -ENOSPC;
	}
	if (capacity > MP3_PCM_CAPACITY) {
		capacity = MP3_PCM_CAPACITY;
	}

	auto &stream = reinterpret_cast<Stream *>(decoder->storage.bytes)->decoder;
	size_t frames = 0;
	auto rc = stream.decode(data, size, reinterpret_cast<uint8_t *>(pcm),
				capacity * sizeof(*pcm), result->consumed, frames);

	result->sample_rate = stream.get_sample_rate();
	result->channels = stream.get_channels();
	result->samples = frames * result->channels;
	switch (rc) {
	case micro_mp3::MP3_STREAM_INFO_READY:
		return 1;
	case micro_mp3::MP3_STREAM_INFO_CHANGED:
		return -ENOTSUP;
	case micro_mp3::MP3_OUTPUT_BUFFER_TOO_SMALL:
		return -ENOSPC;
	case micro_mp3::MP3_OK:
	case micro_mp3::MP3_NEED_MORE_DATA:
		if (result->consumed || result->samples) {
			return 0;
		}
		if (size || !result->channels || stream.incomplete()) {
			return -EBADMSG;
		}
		return -ENODATA;
	default:
		return -EBADMSG;
	}
}
