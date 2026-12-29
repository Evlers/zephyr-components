/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Raw MP4 AAC-LC packet decoder with caller-owned state.
 */

#ifndef ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_AAC_H_
#define ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_AAC_H_

#ifndef __cplusplus
#include <stdalign.h>
#endif
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AAC_DECODER_FRAME_SAMPLES  1024U
#define AAC_DECODER_MAX_CHANNELS   2U
#define AAC_DECODER_PCM16_SAMPLES  (AAC_DECODER_FRAME_SAMPLES * AAC_DECODER_MAX_CHANNELS)

/**
 * @brief Fixed AAC-LC decoder storage.
 *
 * The state is pointer-free and can live in static storage or a noinit section.
 * A decoder instance must not be used from two threads at once.
 */
struct aac_decoder {
	alignas(8) uint8_t state[8200];
	alignas(8) uint8_t scratch[24800];
	uint8_t pcm24[AAC_DECODER_FRAME_SAMPLES * 6U];
	uint32_t sample_rate;
	uint32_t channels;
	uint8_t sr_index;
	uint8_t configured;
};

/**
 * @brief Reset a decoder and clear its AudioSpecificConfig.
 *
 * @param dec Caller-owned decoder storage.
 *
 * @retval 0 Decoder initialized.
 * @retval -EINVAL Invalid pointer.
 */
int aac_decoder_init(struct aac_decoder *dec);

/**
 * @brief Parse an MP4 AudioSpecificConfig and prepare AAC-LC decoding.
 *
 * Only AAC-LC (audio object type 2), 1024-sample frames, mono or stereo,
 * and ISO sampling rates present in the decoder table are accepted.
 *
 * Success resets the decoding history. On error the previous configuration
 * and decoding history remain unchanged.
 *
 * @param dec Initialized decoder.
 * @param config MP4 decoder-specific audio configuration bytes.
 * @param config_size Size of @p config in bytes.
 *
 * @retval 0 Decoder configured.
 * @retval -EINVAL Invalid arguments.
 * @retval -EBADMSG Truncated or malformed configuration.
 * @retval -ENOTSUP Unsupported AAC object type, channel layout, frame length,
 *                  or sample rate.
 */
int aac_decoder_configure(struct aac_decoder *dec, const uint8_t *config, size_t config_size);

/**
 * @brief Decode one raw MP4 AAC-LC access unit to interleaved 16-bit PCM.
 *
 * A malformed, unsupported or channel-mismatched packet resets the filterbank
 * and noise history. The configuration remains valid for the next packet.
 * Invalid arguments leave the decoder state unchanged. PCM is written only
 * on success.
 *
 * @param dec Configured decoder.
 * @param data Raw AAC access unit (no ADTS header).
 * @param size Access unit size in bytes.
 * @param[out] pcm Output buffer with room for
 *                 AAC_DECODER_FRAME_SAMPLES * channels samples.
 * @param[out] samples Samples per channel (1024 on success, zero on failure).
 *
 * @retval 0 Frame decoded.
 * @retval -EINVAL Invalid arguments.
 * @retval -EIO Decoder is not configured.
 * @retval -EBADMSG Malformed access unit or channel mismatch.
 * @retval -ENOTSUP Unsupported bitstream profile.
 */
int aac_decoder_decode(struct aac_decoder *dec, const uint8_t *data, size_t size, int16_t *pcm,
		       uint32_t *samples);

/**
 * @brief Decode one AAC-LC access unit to packed interleaved S24_3LE.
 *
 * @param dec Configured decoder.
 * @param data Raw AAC access unit.
 * @param size Input bytes.
 * @param[out] pcm Borrowed view until the next decoder operation, NULL on failure.
 * @param[out] samples Frames per channel, zero on failure.
 *
 * @retval 0 Decoded 1024 frames with three bytes per channel per frame.
 * @return Negative errno as for aac_decoder_decode().
 */
int aac_decoder_decode_pcm24(struct aac_decoder *dec, const uint8_t *data, size_t size,
			     const uint8_t **pcm, uint32_t *samples);

/**
 * @brief Decode directly into native planar binary32 samples.
 *
 * Planes must not overlap each other, input or state. Discard the output
 * planes on failure.
 *
 * @param dec Configured decoder.
 * @param data Raw AAC access unit.
 * @param size Input bytes.
 * @param[out] left Space for 1024 floats.
 * @param[out] right Space for 1024 floats, optional for mono.
 * @param[out] samples Frames per channel, zero on failure.
 *
 * @retval 0 Decoded one frame.
 * @return Negative errno as for aac_decoder_decode().
 */
int aac_decoder_decode_planar(struct aac_decoder *dec, const uint8_t *data, size_t size,
			      float *left, float *right, uint32_t *samples);

/**
 * @brief Get the configured sample rate in Hz.
 *
 * @param dec Initialized decoder or NULL.
 *
 * @return Configured value or zero for NULL or an unconfigured decoder.
 */
static inline uint32_t aac_decoder_sample_rate(const struct aac_decoder *dec)
{
	return dec != NULL ? dec->sample_rate : 0U;
}

/**
 * @brief Get the configured channel count.
 *
 * @param dec Initialized decoder or NULL.
 *
 * @return Configured value or zero for NULL or an unconfigured decoder.
 */
static inline uint32_t aac_decoder_channels(const struct aac_decoder *dec)
{
	return dec != NULL ? dec->channels : 0U;
}

#ifdef __cplusplus
}
#endif
#endif /* ZEPHYR_INCLUDE_MEDIA_AUDIO_CODECS_AAC_H_ */
