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
#include <zephyr/media/audio/player.h>
#include <zephyr/sys/util.h>

#include "io/pcm_output.h"
#include "io/source.h"
#include "player_shell.h"

/* A request owns its path until the worker has released the file.
 * Neither filesystem access nor DMA waits hold the player lock.
 */
static K_MUTEX_DEFINE(player_lock);
static K_SEM_DEFINE(request, 0, 1);
static K_CONDVAR_DEFINE(idle);
static struct audio_player_status current;
static bool repeat;
static bool initialized;

#define WORKER_PRIORITY MIN(CONFIG_AUDIO_PLAYER_PRIORITY, K_LOWEST_APPLICATION_THREAD_PRIO)

int audio_player_init(const struct device *codec)
{
	const struct audio_codec_driver_api *api;

	if (!codec || !codec->api || !DEVICE_API_IS(audio_codec, codec)) {
		return -EINVAL;
	}
	if (!device_is_ready(codec)) {
		return -ENODEV;
	}
	/* A control-only codec may use a separate I2S device for PCM data. */
	api = DEVICE_API_GET(audio_codec, codec);
	if (!api->configure || !api->start_output || !api->stop_output ||
	    !api->start || !api->stop || !api->write || !api->register_done_callback) {
		return -ENOTSUP;
	}

	k_mutex_lock(&player_lock, K_FOREVER);
	if (initialized) {
		k_mutex_unlock(&player_lock);
		return -EALREADY;
	}
	pcm_output_bind(codec);
	initialized = true;
	k_mutex_unlock(&player_lock);
	if (IS_ENABLED(CONFIG_AUDIO_PLAYER_SHELL)) {
		player_shell_ready();
	}
	return 0;
}

int audio_player_play(const char *path, bool loop)
{
	size_t len = 0;

	if (!path || path[0] != '/' || !path[1]) {
		return -EINVAL;
	}
	while (len < sizeof(current.path) && path[len] != '\0') {
		len++;
	}
	if (len >= sizeof(current.path)) {
		return -ENAMETOOLONG;
	}

	k_mutex_lock(&player_lock, K_FOREVER);
	if (!initialized) {
		k_mutex_unlock(&player_lock);
		return -ENODEV;
	}
	if (current.busy) {
		k_mutex_unlock(&player_lock);
		return -EBUSY;
	}
	pcm_output_reset();
	current = (struct audio_player_status){
		.busy = true,
		.last_result = current.last_result,
	};
	memcpy(current.path, path, len + 1U);
	repeat = loop;
	k_mutex_unlock(&player_lock);
	k_sem_give(&request);
	return 0;
}

int audio_player_stop(void)
{
	int ret = -EALREADY;

	k_mutex_lock(&player_lock, K_FOREVER);
	if (current.busy) {
		pcm_output_cancel();
		/* Cleanup flushes TX work on this queue. Never wait for ourselves. */
		if (k_current_get() == k_work_queue_thread_get(&k_sys_work_q)) {
			ret = -EAGAIN;
		} else {
			ret = k_condvar_wait(&idle, &player_lock, K_SECONDS(3));
		}
	}
	k_mutex_unlock(&player_lock);
	return ret;
}

void audio_player_status(struct audio_player_status *status)
{
	if (!status) {
		return;
	}
	k_mutex_lock(&player_lock, K_FOREVER);
	*status = current;
	pcm_output_snapshot(&status->output);
	k_mutex_unlock(&player_lock);
}

static int fill_block(void *context, uint8_t *block, size_t size, bool *last)
{
	struct audio_source *source = context;
	int ret = audio_source_read(source, block, size, last);

	k_mutex_lock(&player_lock, K_FOREVER);
	current.bytes = source->player.rendered * source->player.frame_bytes;
	current.loops = source->player.loops;
	if (ret != 0 && ret != -ECANCELED) {
		current.read_errors++;
	}
	k_mutex_unlock(&player_lock);
	return ret;
}

static int play_file(const char *path, bool loop)
{
	/* A single worker owns this state. Keep the conversion buffer off its stack. */
	static struct audio_source source;
	int close_ret;
	int ret = audio_source_open(&source, path, loop);

	if (ret != 0) {
		return ret == -ECANCELED ? 0 : ret;
	}

	const struct audio_reader_info *info = audio_reader_get_info(source.reader);
	const struct pcm_stream_format *pcm = &info->pcm;
	const char *format = audio_reader_format_name(info->format);

	k_mutex_lock(&player_lock, K_FOREVER);
	current.duration_ms = info->duration_ms;
	current.format = format;
	current.input = *pcm;
	current.direct = source.player.direct;
	k_mutex_unlock(&player_lock);
	if (IS_ENABLED(CONFIG_AUDIO_PLAYER_SHELL)) {
		player_shell_started(&current, loop);
	}
	ret = pcm_output_play(pcm->sample_rate, pcm->channels, fill_block, &source);
	close_ret = audio_source_close(&source);
	return ret != 0 ? ret : close_ret;
}

static void audio_worker(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	for (;;) {
		int ret;

		k_sem_take(&request, K_FOREVER);
		ret = play_file(current.path, repeat);
		if (IS_ENABLED(CONFIG_AUDIO_PLAYER_SHELL)) {
			player_shell_finished(ret);
		}

		k_mutex_lock(&player_lock, K_FOREVER);
		current.last_result = ret;
		current.busy = false;
		k_condvar_broadcast(&idle);
		k_mutex_unlock(&player_lock);
	}
}

K_THREAD_DEFINE(audio_worker_tid, CONFIG_AUDIO_PLAYER_STACK_SIZE, audio_worker,
		NULL, NULL, NULL, WORKER_PRIORITY, 0, 0);
