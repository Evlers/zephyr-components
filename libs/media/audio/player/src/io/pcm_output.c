/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>

#include <zephyr/audio/codec.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include "pcm_output.h"

#define BLOCK_BYTES CONFIG_AUDIO_PLAYER_BLOCK_BYTES
#define PLAYBACK_BITS CONFIG_AUDIO_PLAYER_PCM_BITS
#define PLAYBACK_BYTES (PLAYBACK_BITS == 16 ? 2U : 4U)
#define BLOCK_COUNT CONFIG_AUDIO_PLAYER_PCM_BLOCKS
#define DMA_SLOTS CONFIG_AUDIO_PLAYER_CODEC_SLOTS

static const struct device *output;
static bool volume_set;
static int volume_level;
static uint8_t storage[BLOCK_COUNT][BLOCK_BYTES] __aligned(32);
static uint8_t silence[BLOCK_BYTES] __aligned(32);
/* Queue block indices, keeping the byte capacity independent of ring_buf settings. */
K_MSGQ_DEFINE_STATIC_TYPE(pcm, uint8_t, BLOCK_COUNT);
static K_MUTEX_DEFINE(tx_lock);
static K_CONDVAR_DEFINE(progress);

BUILD_ASSERT(BLOCK_COUNT <= UINT8_MAX);
BUILD_ASSERT(BLOCK_COUNT > DMA_SLOTS || IS_ENABLED(CONFIG_AUDIO_PLAYER_CODEC_COPIES));
BUILD_ASSERT(BLOCK_BYTES % 32 == 0);

/* A completion can run in interrupt context or inside a codec operation.
 * Tag done events across requests and never call the driver under this lock.
 */
static struct k_spinlock event_lock;
static uintptr_t generation;
static unsigned int completions;
static bool fault;

/* Preserve failed teardown steps across requests. Do not recycle storage until
 * stop has released all borrowed buffers and both callbacks are detached.
 */
static bool need_stop;
static bool done_registered;
static bool error_registered;

/* tx_lock protects session changes, the DMA slots and queue publication.
 * Only the worker writes uncommitted PCM, without holding the lock during I/O.
 */
static struct {
	struct audio_player_output stats;
	int64_t started_ms;
	uint8_t next_block;
	unsigned int outstanding;
	unsigned int leased;
	unsigned int lease_mask;
	int error;
	bool started;
	bool cancelled;
	bool eof;
} tx;

void pcm_output_bind(const struct device *codec)
{
	k_mutex_lock(&tx_lock, K_FOREVER);
	output = codec;
	k_mutex_unlock(&tx_lock);
}

void pcm_output_reset(void)
{
	k_mutex_lock(&tx_lock, K_FOREVER);
	k_spinlock_key_t key = k_spin_lock(&event_lock);

	generation++;
	completions = 0;
	fault = false;
	k_spin_unlock(&event_lock, key);
	memset(&tx, 0, sizeof(tx));
	k_mutex_unlock(&tx_lock);
}

bool pcm_output_cancelled(void)
{
	bool cancelled;

	k_mutex_lock(&tx_lock, K_FOREVER);
	cancelled = tx.cancelled;
	k_mutex_unlock(&tx_lock);
	return cancelled;
}

void pcm_output_cancel(void)
{
	k_mutex_lock(&tx_lock, K_FOREVER);
	tx.cancelled = true;
	k_condvar_signal(&progress);
	k_mutex_unlock(&tx_lock);
}

void pcm_output_snapshot(struct audio_player_output *stats)
{
	k_mutex_lock(&tx_lock, K_FOREVER);
	*stats = tx.stats;
	k_mutex_unlock(&tx_lock);
}

/* Serialize property updates with configuration, writes and teardown. */
static int apply_volume(int level)
{
	const struct audio_codec_driver_api *api = DEVICE_API_GET(audio_codec, output);
	audio_property_value_t value = {.vol = level};
	int ret;

	/* Some codecs write the property immediately, before apply. */
	if (!api->set_property || !api->apply_properties) {
		return -ENOTSUP;
	}
	ret = audio_codec_set_property(output, AUDIO_PROPERTY_OUTPUT_VOLUME,
				       AUDIO_CHANNEL_ALL, value);

	return ret ? ret : audio_codec_apply_properties(output);
}

int audio_player_set_volume(int level)
{
	k_mutex_lock(&tx_lock, K_FOREVER);
	int ret = output ? apply_volume(level) : -ENODEV;

	if (ret == 0) {
		volume_level = level;
		volume_set = true;
	}
	k_mutex_unlock(&tx_lock);
	return ret;
}

int audio_player_get_volume(int *level)
{
	int ret = 0;

	if (!level) {
		return -EINVAL;
	}
	k_mutex_lock(&tx_lock, K_FOREVER);
	if (!output) {
		ret = -ENODEV;
	} else if (!volume_set) {
		ret = -ENODATA;
	} else {
		*level = volume_level;
	}
	k_mutex_unlock(&tx_lock);
	return ret;
}

static void record_error(int ret)
{
	if (ret != 0 && tx.error == 0) {
		tx.error = ret;
	}
}

static void submit_block(void)
{
	uint8_t *block;
	uint8_t index;
	bool available = k_msgq_peek_at(&pcm, &index, tx.leased) == 0;
	int ret;

	if (available) {
		block = storage[index];
	} else {
		if (tx.eof) {
			tx.stats.finished = tx.outstanding == 0U;
			return;
		}
		/* A batch of completions can exhaust the spare block. Leave the
		 * second slot open for the producer while real PCM is in flight.
		 */
		if (tx.outstanding) {
			return;
		}
		tx.stats.underruns++;
		block = silence;
	}

	/* Keep borrowed blocks in the queue until their ordered completions. */
	ret = audio_codec_write(output, block, BLOCK_BYTES);
	if (ret != 0) {
		tx.stats.drops++;
		record_error(ret);
		return;
	}
	if (available) {
		if (IS_ENABLED(CONFIG_AUDIO_PLAYER_CODEC_COPIES)) {
			(void)k_msgq_get(&pcm, &index, K_NO_WAIT);
		} else {
			tx.lease_mask |= BIT(tx.outstanding);
			tx.leased++;
		}
	}
	tx.outstanding++;
	tx.stats.blocks++;
}

static void process_events(struct k_work *work)
{
	ARG_UNUSED(work);

	k_mutex_lock(&tx_lock, K_FOREVER);
	k_spinlock_key_t key = k_spin_lock(&event_lock);
	unsigned int done = completions;
	bool failed = fault;

	completions = 0;
	k_spin_unlock(&event_lock, key);

	if (tx.started && !tx.cancelled && !tx.stats.finished) {
		if (failed || done > tx.outstanding) {
			record_error(-EIO);
		}
		while (done && !tx.error) {
			done--;
			if (tx.lease_mask & 1U) {
				uint8_t released;

				(void)k_msgq_get(&pcm, &released, K_NO_WAIT);
				tx.leased--;
			}
			tx.lease_mask >>= 1;
			tx.outstanding--;
			submit_block();
		}
		k_condvar_signal(&progress);
	}
	k_mutex_unlock(&tx_lock);
}

static K_WORK_DEFINE(tx_work, process_events);

static void tx_done(const struct device *dev, void *token)
{
	ARG_UNUSED(dev);

	k_spinlock_key_t key = k_spin_lock(&event_lock);
	bool current = generation == (uintptr_t)token;

	if (current) {
		completions++;
	}
	k_spin_unlock(&event_lock, key);
	if (current) {
		k_work_submit(&tx_work);
	}
}

static void tx_error(const struct device *dev, uint32_t errors)
{
	ARG_UNUSED(dev);

	if (errors) {
		k_spinlock_key_t key = k_spin_lock(&event_lock);

		fault = true;
		k_spin_unlock(&event_lock, key);
		k_work_submit(&tx_work);
	}
}

static int release_codec(void)
{
	int ret;

	if (need_stop) {
		ret = audio_codec_stop(output, AUDIO_DAI_DIR_TX);
		audio_codec_stop_output(output);
		if (ret != 0) {
			return ret;
		}
		need_stop = false;
	}
	if (done_registered) {
		ret = audio_codec_register_done_callback(output, NULL, NULL, NULL, NULL);
		if (ret != 0) {
			return ret;
		}
		done_registered = false;
	}
	if (error_registered) {
		ret = audio_codec_register_error_callback(output, NULL);
		if (ret != 0) {
			return ret;
		}
		error_registered = false;
	}
	return 0;
}

static int start_codec(uint32_t rate, uint8_t channels)
{
	const struct device *codec = output;
	struct audio_codec_cfg cfg = {
		.dai_type = AUDIO_DAI_TYPE_PCM,
		.dai_route = AUDIO_ROUTE_PLAYBACK,
		.dai_cfg.pcm = {
			.dir = AUDIO_DAI_DIR_TX,
			.pcm_width = (audio_pcm_width_t)PLAYBACK_BITS,
			.channels = channels,
			.block_size = BLOCK_BYTES,
			.samplerate = (audio_pcm_rate_t)rate,
		},
	};
	int ret = audio_codec_configure(codec, &cfg);

	if (ret != 0) {
		return ret;
	}
	if (volume_set) {
		ret = apply_volume(volume_level);
		if (ret != 0) {
			return ret;
		}
	}
	ret = audio_codec_register_error_callback(codec, tx_error);
	if (ret != 0 && ret != -ENOSYS && ret != -ENOTSUP) {
		return ret;
	}
	error_registered = ret == 0;
	ret = audio_codec_register_done_callback(codec, tx_done,
						 (void *)(uintptr_t)generation, NULL, NULL);
	if (ret != 0) {
		return ret;
	}
	done_registered = true;
	audio_codec_start_output(codec);
	ret = audio_codec_start(codec, AUDIO_DAI_DIR_TX);
	if (ret != 0) {
		audio_codec_stop_output(codec);
		return ret;
	}

	need_stop = true;
	tx.started = true;
	tx.started_ms = k_uptime_get();
	for (unsigned int i = 0; i < DMA_SLOTS && !tx.error; i++) {
		submit_block();
	}
	return tx.error;
}

static void stop_codec(void)
{
	tx.started = false;
	if (CONFIG_AUDIO_PLAYER_DRAIN_MS && tx.stats.finished && !tx.error) {
		k_msleep(CONFIG_AUDIO_PLAYER_DRAIN_MS);
	}
	record_error(release_codec());

	/* A fault can arrive during drain or synchronously inside stop. */
	k_spinlock_key_t key = k_spin_lock(&event_lock);
	bool failed = fault || completions > tx.outstanding;

	k_spin_unlock(&event_lock, key);
	if (failed) {
		record_error(-EIO);
	}
	if (tx.error) {
		tx.stats.finished = false;
	}
	tx.stats.elapsed_ms = k_uptime_get() - tx.started_ms;
}

/* The single producer advances in FIFO order. A non-full queue guarantees
 * next_block is free even if the consumer runs during file I/O.
 */
static void produce_block(pcm_fill_fn fill, void *context)
{
	bool last = false;
	int ret;

	k_mutex_unlock(&tx_lock);
	ret = fill(context, storage[tx.next_block], BLOCK_BYTES, &last);
	k_mutex_lock(&tx_lock, K_FOREVER);
	if (tx.cancelled && ret == -ECANCELED) {
		return;
	}
	if (ret != 0) {
		record_error(ret);
		return;
	}
	if (k_msgq_put(&pcm, &tx.next_block, K_NO_WAIT) != 0) {
		record_error(-EIO);
		return;
	}
	tx.next_block = (tx.next_block + 1U) % BLOCK_COUNT;
	tx.eof = last;
	if (tx.started && !tx.error && !tx.cancelled && tx.outstanding < DMA_SLOTS) {
		submit_block();
	}
}

int pcm_output_play(uint32_t rate, uint8_t channels, pcm_fill_fn fill, void *context)
{
	uint32_t block_ms;
	int ret;

	if (fill == NULL) {
		return -EINVAL;
	}
	if (!output || !device_is_ready(output)) {
		return -ENODEV;
	}
	if (!rate || (channels != 1U && channels != 2U)) {
		return -ENOTSUP;
	}
	block_ms = DIV_ROUND_UP(BLOCK_BYTES * 1000ULL, (uint64_t)rate * channels * PLAYBACK_BYTES);

	k_mutex_lock(&tx_lock, K_FOREVER);
	ret = release_codec();
	if (ret != 0) {
		k_mutex_unlock(&tx_lock);
		return ret;
	}
	k_msgq_purge(&pcm);
	k_spinlock_key_t key = k_spin_lock(&event_lock);

	fault = false;
	completions = 0;
	k_spin_unlock(&event_lock, key);
	while (!tx.error && !tx.cancelled && !tx.stats.finished) {
		if (!tx.eof && k_msgq_num_free_get(&pcm) > 0) {
			produce_block(fill, context);
		} else if (!tx.started) {
			/* Start only after prefill, including short files. */
			record_error(start_codec(rate, channels));
		} else {
			ret = k_condvar_wait(&progress, &tx_lock, K_MSEC(4U * block_ms + 1000U));
			if (ret != 0 && !tx.cancelled && !tx.stats.finished) {
				record_error(ret == -EAGAIN ? -ETIMEDOUT : ret);
			}
		}
	}
	bool drain_events = done_registered || error_registered;

	if (tx.started) {
		stop_codec();
	} else {
		record_error(release_codec());
	}
	ret = tx.error;
	k_mutex_unlock(&tx_lock);
	if (drain_events) {
		/* Error events lack a stream token. The single playback worker
		 * drains them before reuse, with sync off its cached stack.
		 */
		static struct k_work_sync sync;

		k_work_submit(&tx_work);
		k_work_flush(&tx_work, &sync);
	}
	return ret;
}
