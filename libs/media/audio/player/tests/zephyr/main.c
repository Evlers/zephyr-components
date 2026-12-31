/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Exercise the file service with a borrowed codec buffer and timer IRQ.
 */

#include <errno.h>
#include <string.h>

#include <zephyr/audio/codec.h>
#include <zephyr/device.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/fs_sys.h>
#include <zephyr/kernel.h>
#include <zephyr/media/audio/player.h>
#if defined(CONFIG_AUDIO_PLAYER_SHELL)
#include <zephyr/shell/shell.h>
#endif
#include <zephyr/sys/byteorder.h>
#include <zephyr/ztest.h>

#define TRACK "/test/track"
#define BLOCK 64U

static uint8_t wav[44 + 8 * BLOCK] = {
	'R', 'I', 'F', 'F', 36, 2, 0, 0, 'W', 'A', 'V', 'E',
	'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
	0x40, 0x1f, 0, 0, 0x80, 0x3e, 0, 0, 2, 0, 16, 0,
	'd', 'a', 't', 'a', 0, 2, 0, 0,
};

static off_t pos;
static int opened;
static int applied;
static int pending;
static bool fail_apply;
static audio_codec_error_callback_t notify_error;
static bool fail_write;
static bool fail_stop;
static bool fail_detach;
static bool fault_at_stop;
static bool configured_while_borrowed;
static bool stall;
static bool corrupted;
static unsigned int completed;
static bool fail_seek;
static bool fail_close;
static bool hold_read;
static size_t payload = sizeof(wav) - 44;
K_MSGQ_DEFINE_STATIC_TYPE(borrowed, const uint8_t *, CONFIG_AUDIO_PLAYER_CODEC_SLOTS);
static K_SEM_DEFINE(read_entered, 0, 1);
static K_SEM_DEFINE(read_resume, 0, 1);
static K_SEM_DEFINE(cancel_done, 0, 1);
static int cancel_result;
static audio_codec_tx_done_callback_t done;
static void *token;
static K_SEM_DEFINE(first_write, 0, 1);

static int mount_test(struct fs_mount_t *mp)
{
	return 0;
}

static int open_test(struct fs_file_t *file, const char *path, fs_mode_t mode)
{
	pos = 0;
	if (!strcmp(path, "/test/exported")) {
		return -EBUSY;
	}
	if (strcmp(path, TRACK) || mode != FS_O_READ) {
		return -ENOENT;
	}
	opened++;
	return 0;
}

static int close_test(struct fs_file_t *file)
{
	return --opened == 0 && !fail_close ? 0 : -EIO;
}

static int seek_test(struct fs_file_t *file, off_t offset, int whence)
{
	if (fail_seek) {
		return -ESPIPE;
	}
	pos = whence == FS_SEEK_END ? (off_t)(44 + payload) + offset : offset;
	return pos < 0 || pos > (off_t)sizeof(wav) ? -EINVAL : 0;
}

static off_t tell_test(struct fs_file_t *file)
{
	return pos;
}

static ssize_t read_test(struct fs_file_t *file, void *dst, size_t size)
{
	if (hold_read) {
		k_sem_give(&read_entered);
		if (k_sem_take(&read_resume, K_SECONDS(6))) {
			return -ETIMEDOUT;
		}
	}
	size = MIN(size, 44 + payload - (size_t)pos);
	memcpy(dst, wav + pos, size);
	pos += size;
	return size;
}

static const struct fs_file_system_t test_fs = {
	.mount = mount_test,
	.open = open_test,
	.close = close_test,
	.lseek = seek_test,
	.tell = tell_test,
	.read = read_test,
};
static struct fs_mount_t volume = {.type = FS_TYPE_EXTERNAL_BASE, .mnt_point = "/test"};

static int set_property(const struct device *dev, audio_property_t property,
			audio_channel_t channel, audio_property_value_t value)
{
	if (property != AUDIO_PROPERTY_OUTPUT_VOLUME || channel != AUDIO_CHANNEL_ALL) {
		return -ENOTSUP;
	}
	if (value.vol < 0 || value.vol > 100) {
		return -EINVAL;
	}
	pending = value.vol;
	return 0;
}

static int apply_properties(const struct device *dev)
{
	if (fail_apply) {
		return -EIO;
	}
	applied = pending;
	return 0;
}

static int register_error(const struct device *dev, audio_codec_error_callback_t callback)
{
	if (!callback && fail_detach) {
		return -EIO;
	}
	notify_error = callback;
	return 0;
}

static int configure(const struct device *dev, struct audio_codec_cfg *cfg)
{
	if (k_msgq_num_used_get(&borrowed) || done || notify_error) {
		configured_while_borrowed = true;
	}
	applied = -1;
	completed = 0;
	if (cfg->dai_type != AUDIO_DAI_TYPE_PCM || cfg->dai_route != AUDIO_ROUTE_PLAYBACK ||
	    cfg->dai_cfg.pcm.dir != AUDIO_DAI_DIR_TX || cfg->dai_cfg.pcm.block_size != BLOCK) {
		return -EINVAL;
	}
	return 0;
}

static void power(const struct device *dev)
{
}

static int start(const struct device *dev, audio_dai_dir_t dir)
{
	return dir == AUDIO_DAI_DIR_TX ? 0 : -EINVAL;
}

static int callbacks(const struct device *dev, audio_codec_tx_done_callback_t tx, void *arg,
		     audio_codec_rx_done_callback_t rx, void *rx_arg)
{
	done = tx;
	token = arg;
	return 0;
}

static void complete(struct k_timer *timer)
{
	const uint8_t *block;

	if (k_msgq_get(&borrowed, &block, K_NO_WAIT)) {
		return;
	}
	size_t offset = (completed * BLOCK) % payload;
	size_t valid = MIN(BLOCK, payload - offset);

	for (size_t i = 0; i < valid; i++) {
		size_t source = IS_ENABLED(CONFIG_AUDIO_PLAYER_PCM_BIG_ENDIAN) ? (i ^ 1U) : i;

		if (block[i] != wav[44 + offset + source]) {
			corrupted = true;
		}
	}
	for (size_t i = valid; i < BLOCK; i++) {
		if (block[i] != 0) {
			corrupted = true;
		}
	}
	completed++;
	done(k_timer_user_data_get(timer), token);
}

static K_TIMER_DEFINE(irq_timer, complete, NULL);

static int write_block(const struct device *dev, uint8_t *block, size_t size)
{
	if (fail_write || size != BLOCK || k_is_in_isr() ||
	    k_msgq_put(&borrowed, &block, K_NO_WAIT)) {
		return -EIO;
	}
	k_sem_give(&first_write);
	if (!stall && !k_timer_remaining_get(&irq_timer)) {
		k_timer_user_data_set(&irq_timer, (void *)dev);
		k_timer_start(&irq_timer, K_MSEC(4), K_MSEC(4));
	}
	return 0;
}

static int stop(const struct device *dev, audio_dai_dir_t dir)
{
	if (fail_stop) {
		return -EIO;
	}
	if (fault_at_stop && notify_error) {
		notify_error(dev, 1);
	}
	k_timer_stop(&irq_timer);
	k_msgq_purge(&borrowed);
	return 0;
}

static DEVICE_API(audio_codec, test_api) = {
	.configure = configure,
	.set_property = IS_ENABLED(TEST_NO_SET) ? NULL : set_property,
	.apply_properties = IS_ENABLED(TEST_NO_APPLY) ? NULL : apply_properties,
	.register_error_callback = register_error,
	.start_output = power,
	.stop_output = power,
	.start = start,
	.stop = stop,
	.write = write_block,
	.register_done_callback = callbacks,
};

DEVICE_DEFINE(test_codec, "test_codec", NULL, NULL, NULL, NULL, POST_KERNEL, 80, &test_api);

/* Same API class, but PCM travels over a separate device. */
static DEVICE_API(audio_codec, control_api) = {
	.configure = configure,
	.start_output = power,
	.stop_output = power,
	.set_property = set_property,
};

DEVICE_DEFINE(control_codec, "control_codec", NULL, NULL, NULL, NULL, POST_KERNEL, 80,
	      &control_api);

static const int unrelated_api;

DEVICE_DEFINE(not_codec, "not_codec", NULL, NULL, NULL, NULL, POST_KERNEL, 80, &unrelated_api);

static struct audio_player_status wait_result(int expected)
{
	struct audio_player_status status;

	for (int i = 0; i < 2000; i++) {
		audio_player_status(&status);
		if (!status.busy) {
			zassert_equal(status.last_result, expected);
			zassert_equal(opened, 0);
			return status;
		}
		k_msleep(1);
	}
	zassert_unreachable();
	return status;
}

static struct audio_player_status wait_idle(int expected)
{
	struct audio_player_status status = wait_result(expected);

	zassert_is_null(notify_error);
	zassert_is_null(done);
	zassert_equal(k_msgq_num_used_get(&borrowed), 0);
	return status;
}

static void check_teardown(const struct device *codec)
{
	const uint8_t *first;

	fault_at_stop = true;
	zassert_ok(audio_player_play(TRACK, false));
	zassert_false(wait_idle(-EIO).output.finished);
	fault_at_stop = false;

	fail_detach = true;
	zassert_ok(audio_player_play(TRACK, false));
	wait_result(-EIO);
	zassert_not_null(notify_error);
	fail_detach = false;

	/* Simulate DMA retaining the first block across failed stops. */
	stall = true;
	fail_stop = true;
	k_sem_reset(&first_write);
	zassert_ok(audio_player_play(TRACK, false));
	zassert_ok(k_sem_take(&first_write, K_SECONDS(1)));
	zassert_ok(k_msgq_peek(&borrowed, &first));
	uint8_t saved[BLOCK];

	memcpy(saved, first, sizeof(saved));
	notify_error(codec, 1);
	wait_result(-EIO);
	wav[44] ^= 1U;
	zassert_ok(audio_player_play(TRACK, false));
	wait_result(-EIO);
	zassert_mem_equal(saved, first, BLOCK);
	wav[44] ^= 1U;
	fail_stop = false;
	stall = false;
	zassert_ok(audio_player_play(TRACK, false));
	zassert_true(wait_idle(0).output.finished);
	zassert_false(configured_while_borrowed);
	zassert_false(corrupted);
}

#if defined(CONFIG_AUDIO_PLAYER_SHELL)
static void check_shell(void)
{
	BUILD_ASSERT(IS_ENABLED(CONFIG_SHELL_BACKEND_DUMMY));

	zassert_not_equal(shell_execute_cmd(NULL, "aplay"), 0);
	zassert_equal(shell_execute_cmd(NULL, "aplay relative.wav"), -EINVAL);
	zassert_equal(shell_execute_cmd(NULL, "aplay " TRACK " invalid"), -EINVAL);
	zassert_not_equal(shell_execute_cmd(NULL, "aplay " TRACK " loop extra"), 0);
	zassert_ok(shell_execute_cmd(NULL, "aplay " TRACK));
	zassert_true(wait_idle(0).output.finished);

	k_sem_reset(&first_write);
	zassert_ok(shell_execute_cmd(NULL, "aplay " TRACK " loop"));
	zassert_ok(k_sem_take(&first_write, K_SECONDS(1)));
	zassert_ok(shell_execute_cmd(NULL, "aplay status"));
	zassert_equal(shell_execute_cmd(NULL, "aplay " TRACK), -EBUSY);
	zassert_ok(shell_execute_cmd(NULL, "aplay volume 23"));
	zassert_equal(applied, 23);
	zassert_ok(shell_execute_cmd(NULL, "aplay volume"));
	zassert_equal(shell_execute_cmd(NULL, "aplay volume x"), -EINVAL);
	zassert_ok(shell_execute_cmd(NULL, "aplay stop"));
	zassert_false(wait_idle(0).output.finished);
	zassert_ok(shell_execute_cmd(NULL, "aplay stop"));

	/* A blocking FS operation can outlive the synchronous stop timeout. */
	hold_read = true;
	zassert_ok(shell_execute_cmd(NULL, "aplay " TRACK));
	zassert_ok(k_sem_take(&read_entered, K_SECONDS(1)));
	zassert_equal(shell_execute_cmd(NULL, "aplay stop"), -EAGAIN);
	zassert_equal(audio_player_play(TRACK, false), -EBUSY);
	hold_read = false;
	k_sem_give(&read_resume);
	zassert_false(wait_idle(0).output.finished);
}
#endif

static void cancel_from_work(struct k_work *work)
{
	ARG_UNUSED(work);
	cancel_result = audio_player_stop();
	k_sem_give(&cancel_done);
}

static K_WORK_DEFINE(cancel_work, cancel_from_work);

static void check_short_tracks(void)
{
	const size_t lengths[] = {2, BLOCK - 2, BLOCK};

	for (size_t i = 0; i < ARRAY_SIZE(lengths); i++) {
		payload = lengths[i];
		sys_put_le32(payload + 36, wav + 4);
		sys_put_le32(payload, wav + 40);
		zassert_ok(audio_player_play(TRACK, false));
		struct audio_player_status status = wait_idle(0);

		zassert_true(status.output.finished);
		zassert_equal(status.output.blocks, 1);
		zassert_equal(status.bytes, payload);
		zassert_equal(completed, 1);
		zassert_false(corrupted);
	}
	payload = sizeof(wav) - 44;
	sys_put_le32(payload + 36, wav + 4);
	sys_put_le32(payload, wav + 40);
}

ZTEST(audio_file, test_service)
{
	char long_path[CONFIG_AUDIO_PLAYER_PATH_MAX + 1];
	const struct device *codec = DEVICE_GET(test_codec);
	int level;

#if !defined(CONFIG_AUDIO_PLAYER_SHELL)
	BUILD_ASSERT(!IS_ENABLED(CONFIG_SHELL));
#endif
	for (size_t i = 44; i < sizeof(wav); i++) {
		wav[i] = (i - 44) / BLOCK + 1 + (i & 1U) * 32U;
	}
	zassert_ok(fs_register(volume.type, &test_fs));
	zassert_ok(fs_mount(&volume));
	/* Check the terminator boundary before binding, without queueing a file. */
	memset(long_path, 'a', sizeof(long_path));
	long_path[0] = '/';
	long_path[sizeof(long_path) - 1] = '\0';
	zassert_equal(audio_player_play(long_path, false), -ENAMETOOLONG);
	long_path[sizeof(long_path) - 2] = '\0';
	zassert_equal(audio_player_play(long_path, false), -ENODEV);
	zassert_equal(audio_player_play(TRACK, false), -ENODEV);
	zassert_equal(audio_player_set_volume(30), -ENODEV);
	zassert_equal(audio_player_get_volume(&level), -ENODEV);
	zassert_equal(audio_player_init(NULL), -EINVAL);
	zassert_true(device_is_ready(DEVICE_GET(not_codec)));
	zassert_equal(audio_player_init(DEVICE_GET(not_codec)), -EINVAL);
	zassert_equal(audio_player_init(DEVICE_GET(control_codec)), -ENOTSUP);
	zassert_equal(audio_player_set_volume(30), -ENODEV);
	zassert_ok(audio_player_init(codec));
	zassert_equal(audio_player_init(codec), -EALREADY);
	zassert_equal(audio_player_get_volume(NULL), -EINVAL);
	zassert_equal(audio_player_get_volume(&level), -ENODATA);
	if (IS_ENABLED(TEST_NO_SET) || IS_ENABLED(TEST_NO_APPLY)) {
		pending = -1;
		zassert_equal(audio_player_set_volume(42), -ENOTSUP);
		zassert_equal(pending, -1);
		zassert_equal(audio_player_get_volume(&level), -ENODATA);
		zassert_ok(audio_player_play(TRACK, false));
		zassert_true(wait_idle(0).output.finished);
		zassert_false(corrupted);
		zassert_equal(applied, -1);
		return;
	}
	zassert_ok(audio_player_set_volume(0));
	zassert_equal(applied, 0);
	zassert_ok(audio_player_set_volume(100));
	zassert_equal(applied, 100);
	zassert_equal(audio_player_set_volume(-1), -EINVAL);
	zassert_equal(audio_player_set_volume(101), -EINVAL);
	fail_apply = true;
	zassert_equal(audio_player_set_volume(42), -EIO);
	zassert_ok(audio_player_get_volume(&level));
	zassert_equal(level, 100);
	zassert_ok(audio_player_play(TRACK, false));
	wait_idle(-EIO);
	fail_apply = false;
	zassert_equal(audio_player_stop(), -EALREADY);
	zassert_equal(audio_player_play("relative", false), -EINVAL);
	zassert_ok(audio_player_play("/test/exported", false));
	wait_idle(-EBUSY);
	zassert_ok(audio_player_play("/test/missing", false));
	wait_idle(-ENOENT);

	fail_close = true;
	fail_seek = true;
	zassert_ok(audio_player_play(TRACK, false));
	wait_idle(-ESPIPE);
	fail_seek = false;
	zassert_ok(audio_player_play(TRACK, false));
	wait_idle(-EIO);
	fail_close = false;
	check_short_tracks();
	check_teardown(codec);

	fail_write = true;
	zassert_ok(audio_player_play(TRACK, false));
	zassert_equal(wait_idle(-EIO).output.drops, 1);
	fail_write = false;
	stall = true;
	zassert_ok(audio_player_play(TRACK, false));
	wait_idle(-ETIMEDOUT);
	k_sem_reset(&first_write);
	zassert_ok(audio_player_play(TRACK, false));
	zassert_ok(k_sem_take(&first_write, K_SECONDS(1)));
	zassert_not_null(notify_error);
	notify_error(codec, 1);
	wait_idle(-EIO);
	k_sem_reset(&first_write);
	zassert_ok(audio_player_play(TRACK, true));
	zassert_ok(k_sem_take(&first_write, K_SECONDS(1)));
	zassert_equal(applied, 100);
	zassert_ok(audio_player_set_volume(37));
	zassert_equal(applied, 37);
	zassert_ok(audio_player_get_volume(&level));
	zassert_equal(level, 37);
	zassert_equal(audio_player_play(TRACK, false), -EBUSY);
	zassert_ok(audio_player_stop());
	wait_idle(0);

	k_sem_reset(&first_write);
	zassert_ok(audio_player_play(TRACK, true));
	zassert_ok(k_sem_take(&first_write, K_SECONDS(1)));
	zassert_true(k_work_submit(&cancel_work) > 0);
	zassert_ok(k_sem_take(&cancel_done, K_SECONDS(1)));
	zassert_equal(cancel_result, -EAGAIN);
	zassert_false(wait_idle(0).output.finished);

	stall = false;
	char path[] = TRACK;

	zassert_ok(audio_player_play(path, false));
	path[1] = 'x';
	struct audio_player_status status = wait_idle(0);

	zassert_true(status.output.finished);
	zassert_equal(status.bytes, sizeof(wav) - 44);
	zassert_equal(status.output.blocks, 8);
	zassert_equal(status.output.underruns, 0);
	zassert_equal(completed, 8);
	zassert_equal(applied, 37);
	zassert_false(corrupted);
	zassert_equal(strcmp(status.path, TRACK), 0);

#if defined(CONFIG_AUDIO_PLAYER_SHELL)
	check_shell();
#endif
}

ZTEST_SUITE(audio_file, NULL, NULL, NULL, NULL, NULL);
