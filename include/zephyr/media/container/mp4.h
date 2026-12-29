/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Seekable MP4 sample access.
 */

#ifndef ZEPHYR_INCLUDE_MEDIA_CONTAINER_MP4_H_
#define ZEPHYR_INCLUDE_MEDIA_CONTAINER_MP4_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MP4_WORKSPACE_BYTES (24U * 1024U)
#define MP4_MAX_TRACKS      4U

/** Single-owner storage. Keep it stationary until all track pointers are retired. */
union mp4_workspace {
	uint64_t align;
	uint8_t bytes[MP4_WORKSPACE_BYTES];
};

/** Read exactly bytes at offset. Return zero or a negative errno. */
typedef int (*mp4_read_at_t)(void *ctx, uint64_t offset, void *dst, size_t bytes);

enum mp4_codec {
	MP4_OTHER,
	MP4_AVC,
	MP4_AAC
};

struct mp4_track {
	enum mp4_codec codec;
	uint32_t timescale;
	uint32_t samples;
	uint64_t duration;
	uint32_t width, height;
	uint32_t sample_rate, channels;
	const uint8_t *sps, *pps, *audio_config;
	size_t sps_size, pps_size, audio_config_size;
	uint8_t nal_length_bytes;
	/* Single media segment after any leading empty edits, if present.
	 * movie_timescale is always set (it falls back to the track timescale).
	 * edit_start is the accumulated empty-edit presentation delay in
	 * movie_timescale ticks; edit_media_time is the starting media time in
	 * track ticks; edit_duration is the segment duration in movie_timescale
	 * ticks. The edit_* fields are zero when the track has no edit list.
	 */
	uint32_t movie_timescale;
	uint64_t edit_start;
	int64_t edit_media_time;
	uint64_t edit_duration;
};

/** All timestamps use the raw media timescale, before movie edit lists. */
struct mp4_sample {
	uint64_t offset;
	uint64_t dts;
	int64_t pts;
	uint32_t duration;
	uint32_t size;
	bool sync;
};

/**
 * @brief Open a classic MP4 file. Reopening resets the entire workspace.
 *
 * @param[out] work Caller-owned storage. No heap allocation or close required.
 * @param[in] read_at Random-access callback for metadata and indexes.
 * @param[in] ctx Callback context retained for the session.
 * @param[in] size File length in bytes.
 *
 * @return Track count on success, negative errno on failure. Edit-list
 *         parsing preserves read errors and returns -EBADMSG for malformed
 *         layouts or -ENOTSUP for unsupported edit sequences.
 */
int mp4_open(union mp4_workspace *work, mp4_read_at_t read_at, void *ctx, uint64_t size);

/**
 * @brief Get immutable track metadata and decoder configuration.
 *
 * @param[in] work Open session.
 * @param[in] id Zero-based track number.
 *
 * @return Track valid until reopen, or NULL for an invalid id.
 */
const struct mp4_track *mp4_track_get(const union mp4_workspace *work, unsigned int id);

/**
 * @brief Read the cumulative number of index and header page fills.
 *
 * @param[in] work Open session.
 *
 * @return Page fills since opening the file.
 */
uint32_t mp4_page_reads(const union mp4_workspace *work);

/**
 * @brief Resolve one sample in decode order, without reading its payload.
 *
 * @param[in,out] work Open session with independent per-track cursors.
 * @param[in] id Zero-based track number.
 * @param[in] index Zero-based sample number.
 * @param[out] sample Sample location and timestamps on success.
 *
 * @retval 0 Sample resolved.
 * @retval -ERANGE Sample index outside the track.
 * @return Other negative parsing or I/O error.
 */
int mp4_sample_get(union mp4_workspace *work, unsigned int id, uint32_t index,
		   struct mp4_sample *sample);

/**
 * @brief Find the last sync sample at or before a media decode timestamp.
 *
 * @param[in,out] work Open session.
 * @param[in] id Zero-based track number.
 * @param[in] dts Target in track ticks.
 * @param[out] index Zero-based sample number.
 *
 * @retval 0 Sync sample found.
 * @retval -ERANGE Target past the end.
 * @retval -ENOENT No preceding sync sample.
 * @return Other negative parsing or I/O error.
 */
int mp4_seek_sync(union mp4_workspace *work, unsigned int id, uint64_t dts, uint32_t *index);

#ifdef __cplusplus
}
#endif
#endif
