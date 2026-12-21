/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 Thomas Geraghty */

/**
 * Clean-room ISO/IEC 14496-3 Subpart 4 stereo/mono AAC-LC decoder.
 *
 * Design invariants:
 * - Zero heap allocations, zero mutable globals, zero runtime math library calls, zero interrupt
 *   hold-offs.
 * - Pointer-free, 8-byte-aligned per-stream state (`struct mpeg_aac_state`, 8,200 B) and caller-
 *   supplied shared scratch (`struct mpeg_aac_scratch`, 24,800 B).
 * - Stereo/mono AAC-LC only (no SBR/HE-AAC/PS/SSR/Main/5.1); skips `ID_FIL`, `ID_DSE`, `ID_PCE`
 *   cleanly.
 * - Supports both ADTS-framed streams and raw `raw_data_block()` access units (e.g. from MP4/M4A),
 *   outputting normalised `[-1.0, +1.0]` planar floats or interleaved signed 24-bit little-endian
 *   stereo PCM.
 */
#ifndef MPEG_AAC_H
#define MPEG_AAC_H

#include <stdint.h>

#include "mpeg_platform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MPEG_AAC_FRAME_SAMPLES 1024u
#define MPEG_AAC_MAX_GROUPS 8u
#define MPEG_AAC_MAX_SFB 52u
#define MPEG_AAC_MAX_TNS_ORDER 20u

/** Decode status codes reported in `mpeg_aac_frame_info.status`. */
enum mpeg_aac_status {
    /** A complete 1,024-sample AAC-LC frame was decoded into the output buffer. */
    MPEG_AAC_STATUS_OK = 0u,
    /** No complete ADTS frame was found in the input slice. */
    MPEG_AAC_STATUS_NEED_DATA = 1u,
    /** The bitstream payload was malformed or exceeded AAC-LC syntax limits. */
    MPEG_AAC_STATUS_BAD_FRAME = 2u,
    /** The stream uses an unsupported profile, multi-block ADTS frame, or channel configuration. */
    MPEG_AAC_STATUS_UNSUPPORTED = 3u
};

/** Per-stream persistent AAC-LC decoder state (8,200 bytes, 8-byte aligned, pointer-free). */
struct mpeg_aac_state {
    MPEG_ALIGNED(8) float overlap[2][MPEG_AAC_FRAME_SAMPLES];
    uint32_t pns_seed;
    uint8_t prev_window_shape[2];
    uint8_t reserved[2];
};

struct mpeg_aac_tns_filter {
    uint8_t length;
    uint8_t order;
    uint8_t direction;
    uint8_t pad;
    float lpc[MPEG_AAC_MAX_TNS_ORDER];
};

/** The IMDCT's FFT workspace, which a long window with pulses holds its quantised coefficients in first. */
union mpeg_aac_transform {
    float fft_buf[MPEG_AAC_FRAME_SAMPLES];
    int16_t quant[MPEG_AAC_FRAME_SAMPLES];
};

/** Shared per-call scratch workspace (24,800 bytes, 8-byte aligned, pointer-free). */
struct mpeg_aac_scratch {
    MPEG_ALIGNED(8) float spec[2][MPEG_AAC_FRAME_SAMPLES];
    float out[2][MPEG_AAC_FRAME_SAMPLES];
    union mpeg_aac_transform transform;
    struct mpeg_aac_tns_filter tns_filt[2][MPEG_AAC_MAX_GROUPS];
    int16_t sf[2][MPEG_AAC_MAX_GROUPS][MPEG_AAC_MAX_SFB];
    uint8_t sect_cb[2][MPEG_AAC_MAX_GROUPS][MPEG_AAC_MAX_SFB];
    uint8_t ms_used[MPEG_AAC_MAX_GROUPS][MPEG_AAC_MAX_SFB];
    uint8_t tns_n_filt[2][MPEG_AAC_MAX_GROUPS];
    uint8_t group_len[2][MPEG_AAC_MAX_GROUPS];
    uint8_t window_sequence[2];
    uint8_t window_shape[2];
    uint8_t max_sfb[2];
    uint8_t num_window_groups[2];
    uint8_t pulse_present[2];
    uint8_t pulse_num[2];
    uint8_t pulse_start_sfb[2];
    uint8_t ms_mask_present;
    uint8_t common_window;
    uint8_t pulse_offset[2][4];
    uint8_t pulse_amp[2][4];
};

/** Metadata reported for each AAC-LC decode call (24 bytes, pointer-free). */
struct mpeg_aac_frame_info {
    /** Total input bytes consumed (leading skipped bytes + frame length, or 0 on `NEED_DATA`). */
    uint32_t frame_bytes;
    /** Byte offset in the input slice where the ADTS sync header began (0 for raw AU or `NEED_DATA`). */
    uint32_t frame_offset;
    /** Decoded samples per channel: `1,024` on `MPEG_AAC_STATUS_OK`, `0` otherwise. */
    uint32_t samples_per_channel;
    /** Channel count decoded: `1` (mono) or `2` (stereo). */
    uint32_t channels;
    /** Output sample rate in Hz (7,350 to 96,000). */
    uint32_t sample_rate_hz;
    /** `enum mpeg_aac_status` value. */
    uint32_t status;
};

MPEG_STATIC_ASSERT(sizeof(struct mpeg_aac_state) == 8200u, "mpeg_aac_state_size_check");
MPEG_STATIC_ASSERT(MPEG_ALIGNOF(struct mpeg_aac_state) == 8u, "mpeg_aac_state_align_check");
MPEG_STATIC_ASSERT(sizeof(struct mpeg_aac_scratch) == 24800u, "mpeg_aac_scratch_size_check");
MPEG_STATIC_ASSERT(MPEG_ALIGNOF(struct mpeg_aac_scratch) == 8u, "mpeg_aac_scratch_align_check");
MPEG_STATIC_ASSERT(sizeof(struct mpeg_aac_frame_info) == 24u, "mpeg_aac_info_size_check");

/** Resets persistent overlap-add history, previous window shapes, and deterministic PNS seed. `state` must be non-NULL. */
void mpeg_aac_init(struct mpeg_aac_state *state);

/**
 * Decodes one ADTS-framed AAC-LC frame into planar stereo float buffers (`1,024` samples each;
 * mono streams are duplicated to `right` when `right != NULL`).
 *
 * - `state` and `scratch` must be non-NULL and must not alias each other or any input/output buffer.
 * - `left` must be non-NULL (else returns `0` with `MPEG_AAC_STATUS_BAD_FRAME`); `left` and `right`
 *   (when both non-NULL) must hold at least `MPEG_AAC_FRAME_SAMPLES` floats and must not alias for
 *   stereo streams.
 * - `info` may be NULL.
 * - On `MPEG_AAC_STATUS_NEED_DATA` (including `adts == NULL`), `info->frame_bytes` and
 *   `info->frame_offset` are `0`.
 *
 * Returns `info->samples_per_channel` (`1,024` on `MPEG_AAC_STATUS_OK`, `0` otherwise).
 */
uint32_t mpeg_aac_decode_adts_planar(struct mpeg_aac_state *state, struct mpeg_aac_scratch *scratch,
                                     const uint8_t *adts, uint32_t adts_bytes, float *left, float *right,
                                     struct mpeg_aac_frame_info *info);

/**
 * Decodes one ADTS-framed AAC-LC frame directly into interleaved signed 24-bit little-endian
 * stereo PCM (6 bytes/frame: L24 then R24).
 *
 * By default (`MPEG_PCM24_HEADROOM_SHIFT == 0`), nominal `[-1.0, +1.0)` maps to full-scale signed
 * 24-bit `[-2^23, 2^23 - 1]` (clamped, NaN mapped to 0, truncated toward zero). Setting
 * `MPEG_PCM24_HEADROOM_SHIFT` to `N` scales by `2^(23 - N)` to preserve `6*N` dB of headroom.
 *
 * - `state` and `scratch` must be non-NULL and must not alias each other or any input/output buffer.
 * - `info` may be NULL.
 * - `pcm_out` must be non-NULL and hold at least `MPEG_AAC_FRAME_SAMPLES * 6` (6,144) bytes. If
 *   `pcm_out == NULL`, returns `0` with `MPEG_AAC_STATUS_BAD_FRAME` without modifying `state`.
 * - On `MPEG_AAC_STATUS_NEED_DATA` (including `adts == NULL`), `info->frame_bytes` is `0` and
 *   `pcm_out` is untouched.
 *
 * Returns `info->samples_per_channel` (`1,024` on `MPEG_AAC_STATUS_OK`, `0` otherwise).
 */
uint32_t mpeg_aac_decode_adts_pcm24(struct mpeg_aac_state *state, struct mpeg_aac_scratch *scratch, const uint8_t *adts,
                                    uint32_t adts_bytes, uint8_t *pcm_out, struct mpeg_aac_frame_info *info);

/**
 * Decodes one raw `raw_data_block()` AAC-LC access unit (e.g. from MP4/M4A without ADTS header)
 * for sampling frequency index `sr_index` (`0..12`, ISO/IEC 14496-3 Table 1.18) into planar stereo
 * float buffers (`1,024` samples each; mono streams are duplicated to `right` when `right != NULL`).
 *
 * - `state` and `scratch` must be non-NULL and must not alias each other or any input/output buffer.
 * - `left` must be non-NULL (else returns `0` with `MPEG_AAC_STATUS_BAD_FRAME`); `left` and `right`
 *   (when both non-NULL) must hold at least `MPEG_AAC_FRAME_SAMPLES` floats and must not alias for
 *   stereo streams.
 * - `info` may be NULL.
 *
 * Returns `info->samples_per_channel` (`1,024` on `MPEG_AAC_STATUS_OK`, `0` otherwise).
 */
uint32_t mpeg_aac_decode_raw_planar(struct mpeg_aac_state *state, struct mpeg_aac_scratch *scratch,
                                    const uint8_t *payload, uint32_t payload_bytes, uint32_t sr_index, float *left,
                                    float *right, struct mpeg_aac_frame_info *info);

/**
 * Decodes one raw `raw_data_block()` AAC-LC access unit directly into interleaved signed 24-bit
 * little-endian stereo PCM (6 bytes/frame: L24 then R24).
 *
 * By default (`MPEG_PCM24_HEADROOM_SHIFT == 0`), nominal `[-1.0, +1.0)` maps to full-scale signed
 * 24-bit `[-2^23, 2^23 - 1]` (clamped, NaN mapped to 0, truncated toward zero). Setting
 * `MPEG_PCM24_HEADROOM_SHIFT` to `N` scales by `2^(23 - N)` to preserve `6*N` dB of headroom.
 *
 * - `state` and `scratch` must be non-NULL and must not alias each other or any input/output buffer.
 * - `info` may be NULL.
 * - `pcm_out` must be non-NULL and hold at least `MPEG_AAC_FRAME_SAMPLES * 6` (6,144) bytes. If
 *   `pcm_out == NULL`, returns `0` with `MPEG_AAC_STATUS_BAD_FRAME` without modifying `state`.
 * - Mono frames duplicate the mono channel into both L24 and R24.
 *
 * Returns `info->samples_per_channel` (`1,024` on `MPEG_AAC_STATUS_OK`, `0` otherwise).
 */
uint32_t mpeg_aac_decode_raw_pcm24(struct mpeg_aac_state *state, struct mpeg_aac_scratch *scratch,
                                   const uint8_t *payload, uint32_t payload_bytes, uint32_t sr_index, uint8_t *pcm_out,
                                   struct mpeg_aac_frame_info *info);

#ifdef __cplusplus
}
#endif

#endif
