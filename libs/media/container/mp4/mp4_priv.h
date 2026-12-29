/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Internal MP4 sample tables and fixed storage.
 */

#ifndef MP4_PRIV_H_
#define MP4_PRIV_H_

#include <errno.h>
#include <string.h>
#include <zephyr/media/container/mp4.h>
#include "minimp4.h"

#define MP4_PAGE_BYTES   1024U
#define MP4_PAGES        12U
#define MP4_MEDIA_RANGES 8U

struct table {
	uint64_t pos;
	uint32_t count;
};

struct run {
	uint64_t ticks;
	uint32_t row, first, count, value;
};

struct cursor {
	struct run time, composition;
	uint32_t group, first_sample, first_chunk;
	uint32_t next, chunk;
	uint64_t offset;
};

struct index_track {
	struct mp4_track info;
	struct table sizes, chunks, mapping, times, offsets, sync;
	struct cursor cursor;
	struct run time_marks[12], composition_marks[12];
	uint32_t sync_first, sync_end;
	uint32_t fixed_size;
	bool wide, signed_offsets;
	bool has_edit;
	uint64_t edit_start_movie;
	int64_t edit_media_time;
	uint64_t edit_duration_movie;
};

struct page {
	uint64_t offset;
	uint32_t age;
	uint8_t data[MP4_PAGE_BYTES];
};

struct session {
	mp4_read_at_t read_at;
	void *ctx;
	uint64_t size;
	unsigned int count, media_count;
	struct {
		uint64_t start, end;
	} media[MP4_MEDIA_RANGES];
	struct index_track tracks[MP4_MAX_TRACKS];
	struct page pages[MP4_PAGES];
	uint32_t clock, reads;
	MP4D_track_t raw[MP4_MAX_TRACKS];
	uint8_t configs[6144];
	size_t used;
	uint32_t movie_timescale;
	int error;
};

_Static_assert(sizeof(struct session) <= MP4_WORKSPACE_BYTES, "MP4 workspace too small");
_Static_assert(_Alignof(struct session) <= _Alignof(union mp4_workspace), "MP4 alignment");

/**
 * @brief Read an unaligned big-endian word.
 *
 * @param p Pointer to four input bytes.
 *
 * @return Host-endian value.
 */
static inline uint32_t be32(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/** @brief Read an unaligned big-endian 16-bit word. */
static inline uint16_t be16(const uint8_t *p)
{
	return (uint16_t)((uint16_t)p[0] << 8 | p[1]);
}

/** @brief Read an unaligned big-endian 64-bit word. */
static inline uint64_t be64(const uint8_t *p)
{
	return (uint64_t)be32(p) << 32 | be32(p + 4);
}

/**
 * @brief Copy metadata across page boundaries.
 *
 * @param[in,out] s Session and LRU cache.
 * @param[in] pos Absolute file offset.
 * @param[out] dst Destination buffer.
 * @param[in] len Bytes to copy.
 *
 * @return Zero or a negative errno.
 */
int mp4_cached_read(struct session *s, uint64_t pos, void *dst, size_t len);
#endif
