/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Paged sample addressing, timestamps and random access.
 */

#include "mp4_priv.h"

static int entry(struct session *s, const struct table *table, uint32_t i, uint8_t *buf,
		 size_t width)
{
	if (i >= table->count) {
		return -EBADMSG;
	}
	return mp4_cached_read(s, table->pos + (uint64_t)i * width, buf, width);
}

static int word(struct session *s, const struct table *table, uint32_t i, uint32_t *value)
{
	uint8_t buf[4];
	int rc = entry(s, table, i, buf, sizeof(buf));
	if (!rc) {
		*value = be32(buf);
	}
	return rc;
}

/* Seek by time in stts or by sample in stts/ctts. Skip complete runs without
 * expanding them. Only stts values advance the decoding clock.
 */
static int locate_run(struct session *s, struct index_track *t, const struct table *table,
		      struct run *r, uint64_t target, bool by_time)
{
	bool timed = table == &t->times;
	struct run *marks = timed ? t->time_marks : t->composition_marks;
	const uint32_t slots = sizeof(t->time_marks) / sizeof(t->time_marks[0]);
	const uint32_t interval = table->count / slots + 1;

	if (target < (by_time ? r->ticks : r->first)) {
		*r = (struct run){0};
	}
	/* Populate sparse checkpoints only when a run is actually visited.
	 * A backward seek can then resume near the target even on VFR tracks.
	 */
	if (r->first != target || by_time) {
		for (uint32_t i = 0; i < slots; ++i) {
			if (marks[i].row > r->row &&
			    (by_time ? marks[i].ticks : marks[i].first) <= target) {
				*r = marks[i];
			}
		}
	}
	for (;;) {
		if (!r->count) {
			uint8_t buf[8];
			int rc = entry(s, table, r->row, buf, sizeof(buf));
			if (rc) {
				return rc;
			}
			r->count = be32(buf);
			r->value = be32(buf + 4);
			if (!r->count || r->count > t->info.samples - r->first ||
			    (timed && !r->value) ||
			    ((r->first + r->count == t->info.samples) !=
			     (r->row + 1 == table->count))) {
				return -EBADMSG;
			}
			if (r->row % interval == 0) {
				marks[r->row / interval] = *r;
			}
		}
		uint64_t end = r->ticks + (uint64_t)r->count * r->value;
		if (target < (by_time ? end : r->first + r->count)) {
			return 0;
		}
		if (++r->row == table->count) {
			return -ERANGE;
		}
		r->first += r->count;
		r->count = 0;
		if (timed) {
			r->ticks = end;
		}
	}
}

static int sync_before(struct session *s, struct index_track *t, uint32_t target, uint32_t *index)
{
	if (!t->sync.pos) {
		*index = target;
		return 0;
	}
	if (target >= t->sync_first && target < t->sync_end) {
		*index = t->sync_first;
		return 0;
	}
	uint32_t lo = 0, hi = t->sync.count;
	uint32_t end = t->info.samples;
	uint32_t found = 0;
	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2;
		uint32_t value;
		int rc = word(s, &t->sync, mid, &value);
		if (rc || !value || value > t->info.samples) {
			return rc ? rc : -EBADMSG;
		}
		if (value - 1 <= target) {
			found = value;
			lo = mid + 1;
		} else {
			end = value - 1;
			hi = mid;
		}
	}
	if (!found) {
		return -ENOENT;
	}
	t->sync_first = found - 1;
	t->sync_end = end;
	*index = t->sync_first;
	return 0;
}

int mp4_seek_sync(union mp4_workspace *work, unsigned int id, uint64_t dts, uint32_t *index)
{
	struct session *s = (void *)work;
	if (!mp4_track_get(work, id) || !index) {
		return -EINVAL;
	}
	struct index_track *t = &s->tracks[id];
	struct run run = t->cursor.time;
	int rc = locate_run(s, t, &t->times, &run, dts, true);
	if (rc) {
		return rc;
	}
	uint32_t target = run.first + (dts - run.ticks) / run.value;
	rc = sync_before(s, t, target, index);
	if (!rc) {
		t->cursor.time = run;
	}
	return rc;
}

static int sample_size(struct session *s, const struct index_track *t, uint32_t i, uint32_t *size)
{
	if (t->fixed_size) {
		*size = t->fixed_size;
		return 0;
	}
	return word(s, &t->sizes, i, size);
}

/* stsc uses one-based chunk numbers. Cursor fields are zero-based. */
static int locate_chunk(struct session *s, const struct index_track *t, struct cursor *c,
			uint32_t index, uint32_t *chunk, uint32_t *first)
{
	if (index < c->first_sample) {
		c->first_chunk = c->first_sample = c->group = 0;
	}
	for (;;) {
		uint8_t buf[12];
		int rc = entry(s, &t->mapping, c->group, buf, sizeof(buf));
		if (rc) {
			return rc;
		}
		uint32_t per = be32(buf + 4);
		uint32_t end = t->chunks.count;
		if (be32(buf) != c->first_chunk + 1 || !per || be32(buf + 8) != 1) {
			return -EBADMSG;
		}
		bool last = c->group + 1 == t->mapping.count;
		if (!last) {
			rc = entry(s, &t->mapping, c->group + 1, buf, sizeof(buf));
			if (rc) {
				return rc;
			}
			end = be32(buf) - 1;
			if (end <= c->first_chunk || end >= t->chunks.count) {
				return -EBADMSG;
			}
		}
		uint64_t span = (uint64_t)(end - c->first_chunk) * per;
		uint32_t remaining = t->info.samples - c->first_sample;
		if (span > remaining || last != (span == remaining)) {
			return -EBADMSG;
		}
		uint32_t delta = index - c->first_sample;
		if (delta < span) {
			*chunk = c->first_chunk + delta / per;
			*first = index - delta % per;
			return 0;
		}
		c->group++;
		c->first_sample += span;
		c->first_chunk = end;
	}
}

static int locate_bytes(struct session *s, const struct index_track *t, struct cursor *c,
			uint32_t i, struct mp4_sample *out)
{
	uint32_t chunk, first;
	int rc = locate_chunk(s, t, c, i, &chunk, &first);
	if (rc) {
		return rc;
	}
	if (i != first && c->next == i && c->chunk == chunk) {
		out->offset = c->offset;
	} else {
		uint8_t buf[8];
		rc = entry(s, &t->chunks, chunk, buf, t->wide ? 8 : 4);
		if (rc) {
			return rc;
		}
		out->offset = t->wide ? ((uint64_t)be32(buf) << 32) | be32(buf + 4) : be32(buf);
		uint64_t skip = (uint64_t)(i - first) * t->fixed_size;
		if (!t->fixed_size) {
			for (uint32_t j = first; j < i; ++j) {
				uint32_t bytes;
				rc = sample_size(s, t, j, &bytes);
				if (rc) {
					return rc;
				}
				skip += bytes;
			}
		}
		if (out->offset > s->size || skip > s->size - out->offset) {
			return -EBADMSG;
		}
		out->offset += skip;
	}
	rc = sample_size(s, t, i, &out->size);
	if (rc || !out->size) {
		return rc ? rc : -EBADMSG;
	}
	for (unsigned int j = 0; j < s->media_count; ++j) {
		if (out->offset >= s->media[j].start &&
		    out->offset + out->size <= s->media[j].end) {
			c->chunk = chunk;
			c->next = i + 1;
			c->offset = out->offset + out->size;
			return 0;
		}
	}
	return -EBADMSG;
}

int mp4_sample_get(union mp4_workspace *work, unsigned int id, uint32_t index,
		   struct mp4_sample *sample)
{
	struct session *s = (void *)work;
	if (!mp4_track_get(work, id) || !sample) {
		return -EINVAL;
	}
	struct index_track *t = &s->tracks[id];
	if (index >= t->info.samples) {
		return -ERANGE;
	}
	/* Commit only after every page has been read and validated. */
	struct cursor c = t->cursor;
	struct mp4_sample out = {0};
	int rc = locate_run(s, t, &t->times, &c.time, index, false);
	if (rc) {
		return rc;
	}
	out.duration = c.time.value;
	out.dts = c.time.ticks + (uint64_t)(index - c.time.first) * out.duration;
	int64_t delta = 0;
	if (t->offsets.pos) {
		rc = locate_run(s, t, &t->offsets, &c.composition, index, false);
		if (rc) {
			return rc;
		}
		delta = c.composition.value;
		if (t->signed_offsets) {
			delta = (int32_t)delta;
		}
	}
	if (out.dts > INT64_MAX || (delta > 0 && out.dts > (uint64_t)(INT64_MAX - delta))) {
		return -EOVERFLOW;
	}
	out.pts = (int64_t)out.dts + delta;
	uint32_t sync;
	rc = sync_before(s, t, index, &sync);
	if (rc && rc != -ENOENT) {
		return rc;
	}
	out.sync = !rc && sync == index;
	rc = locate_bytes(s, t, &c, index, &out);
	if (!rc) {
		t->cursor = c;
		*sample = out;
	}
	return rc;
}
