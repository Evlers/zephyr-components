/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AUDIO_AAC_INTERNAL_H_
#define AUDIO_AAC_INTERNAL_H_

#include <zephyr/media/audio/codecs/aac.h>

#include "reader.h"

#if defined(CONFIG_AUDIO_READER_AAC_PCM16)
#define AAC_SAMPLE_BYTES 2U
#else
#define AAC_SAMPLE_BYTES 3U
#endif

#if defined(CONFIG_AUDIO_READER_M4A)
#include <zephyr/media/container/mp4.h>

struct m4a_track {
	union mp4_workspace demux;
	const struct mp4_track *info;
	unsigned int id;
	uint32_t index;
	int64_t cursor;
	int64_t edit;
	int64_t end;
};
#endif

/* A single reader owns the decoder and consumes each borrowed PCM view
 * before decoding another access unit.
 */
struct aac_file {
	struct audio_reader base;
	struct aac_decoder decoder;
	uint8_t packet[8192];
#if defined(CONFIG_AUDIO_READER_AAC_PCM16)
	int16_t samples[AAC_DECODER_PCM16_SAMPLES];
#endif
	const uint8_t *pcm;
	size_t available;
	uint64_t silence;
	enum audio_reader_format format;
	union {
#if defined(CONFIG_AUDIO_READER_M4A)
		struct m4a_track m4a;
#endif
#if defined(CONFIG_AUDIO_READER_ADTS)
		struct {
			uint64_t offset;
			uint8_t config[2];
		} adts;
#endif
	};
};

/**
 * @brief Decode the current access unit into the reader's PCM view.
 *
 * @param[in,out] stream Configured stream with packet bytes already loaded.
 * @param size Number of bytes in the access unit.
 *
 * @retval 0 One complete frame decoded.
 * @return Negative decoder error.
 */
int reader_aac_unpack(struct aac_file *stream, size_t size);

/**
 * @brief Read one ADTS frame and reject midstream configuration changes.
 *
 * @param[in,out] stream Decoder and ADTS cursor.
 * @param[in,out] in Open input file.
 *
 * @retval 0 Frame decoded or clean EOF with zero available bytes.
 * @return Negative framing, input or decoder error.
 */
int reader_adts_next(struct aac_file *stream, struct audio_input *in);

/**
 * @brief Open the first AAC track and calculate its presentation interval.
 *
 * @param[in,out] stream Initialized decoder and MP4 workspace.
 * @param[in,out] in Open input file retained until playback ends.
 * @param[out] duration_ms Presentation length in milliseconds.
 *
 * @retval 0 Track ready.
 * @retval -ENOTSUP No supported audio track.
 * @return Negative container, decoder or file error.
 */
int reader_m4a_open(struct aac_file *stream, struct audio_input *in, uint32_t *duration_ms);

/**
 * @brief Decode through priming samples and apply the track's edit list.
 *
 * @param[in,out] stream Decoder and track cursor.
 * @param[in,out] in Open input file.
 *
 * @retval 0 Frame ready or clean EOF with zero available bytes.
 * @return Negative container, decoder or file error.
 */
int reader_m4a_next(struct aac_file *stream, struct audio_input *in);

#endif /* AUDIO_AAC_INTERNAL_H_ */
