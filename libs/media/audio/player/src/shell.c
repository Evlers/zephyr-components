/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <limits.h>
#include <string.h>

#include <zephyr/media/audio/player.h>
#include <zephyr/shell/shell.h>
#include <zephyr/shell/shell_string_conv.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "player_shell.h"

#define AUDIO_FORMATS IF_ENABLED(CONFIG_AUDIO_READER_WAV, ("WAV ")) \
	IF_ENABLED(CONFIG_AUDIO_READER_MP3, ("MP3 ")) \
	IF_ENABLED(CONFIG_AUDIO_READER_ADTS, ("AAC ")) \
	IF_ENABLED(CONFIG_AUDIO_READER_M4A, ("M4A ")) \
	IF_ENABLED(CONFIG_AUDIO_READER_FLAC, ("FLAC ")) \
	IF_ENABLED(CONFIG_AUDIO_READER_VORBIS, ("Ogg Vorbis ")) \
	IF_ENABLED(CONFIG_AUDIO_READER_OPUS, ("Ogg Opus "))

void player_shell_ready(void)
{
	printk("aplay: " AUDIO_FORMATS "playback ready\n");
	printk("aplay <path> [loop] | aplay stop | aplay status | aplay volume [level]\n");
}

void player_shell_started(const struct audio_player_status *status, bool loop)
{
	const struct pcm_stream_format *pcm = &status->input;

	printk("aplay: %s: %u Hz %s %s/%u -> %u-bit %s, %s%s\n", status->path,
	       pcm->sample_rate, pcm->channels == 1U ? "mono" : "stereo",
	       pcm_format_name(pcm->format), pcm->valid_bits, CONFIG_AUDIO_PLAYER_PCM_BITS,
	       status->direct ? "direct" : "converted", status->format, loop ? " (loop)" : "");
}

void player_shell_finished(int ret)
{
	struct audio_player_status status;
	const struct audio_player_output *out = &status.output;

	audio_player_status(&status);
	if (ret != 0) {
		printk("aplay: %s failed: %d (%lld ms, blocks=%u underruns=%u drops=%u "
		       "loops=%u read_errors=%u)\n", status.path, ret, (long long)out->elapsed_ms,
		       out->blocks, out->underruns, out->drops, status.loops, status.read_errors);
	} else {
		printk("aplay: %s %s: %lld ms, blocks=%u underruns=%u drops=%u loops=%u "
		       "read_errors=%u\n", status.path, out->finished ? "done" : "stopped",
		       (long long)out->elapsed_ms, out->blocks, out->underruns, out->drops,
		       status.loops, status.read_errors);
	}
}

static int cmd_play(const struct shell *sh, size_t argc, char **argv)
{
	bool loop = argc == 3U;
	int ret;

	if (loop && strcmp(argv[2], "loop") != 0) {
		shell_error(sh, "usage: aplay <path> [loop]");
		return -EINVAL;
	}
	ret = audio_player_play(argv[1], loop);
	switch (ret) {
	case 0:
		shell_print(sh, "aplay: play requested: %s%s", argv[1], loop ? " (loop)" : "");
		break;
	case -EBUSY:
		shell_error(sh, "aplay: busy, run 'aplay stop' first");
		break;
	case -ENAMETOOLONG:
		shell_error(sh, "path too long (max %u)", CONFIG_AUDIO_PLAYER_PATH_MAX - 1U);
		break;
	case -EINVAL:
		shell_error(sh, "use an absolute filesystem path");
		break;
	default:
		shell_error(sh, "play failed: %d", ret);
	}
	return ret;
}

static int cmd_stop(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	int ret = audio_player_stop();

	switch (ret) {
	case 0:
		shell_print(sh, "aplay: stopped");
		break;
	case -EALREADY:
		shell_print(sh, "aplay: idle");
		return 0;
	case -EAGAIN:
		shell_print(sh, "aplay: stop requested");
		break;
	default:
		shell_error(sh, "stop failed: %d", ret);
	}
	return ret;
}

static int cmd_status(const struct shell *sh, size_t argc, char **argv)
{
	struct audio_player_status status;
	int level;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	audio_player_status(&status);
	shell_print(sh, "state=%s last_result=%d", status.busy ? "busy" : "idle",
		    status.last_result);
	if (status.input.sample_rate) {
		shell_print(sh, "file: %s (%u Hz %s %s)", status.path, status.input.sample_rate,
			    status.input.channels == 1U ? "mono" : "stereo", status.format);
		shell_print(sh, "pcm: %s/%u -> %u-bit %s", pcm_format_name(status.input.format),
			    status.input.valid_bits, CONFIG_AUDIO_PLAYER_PCM_BITS,
			    status.direct ? "direct" : "converted");
		if (status.duration_ms) {
			shell_print(sh, "duration: %u ms", status.duration_ms);
		}
	}
	shell_print(sh, "app: blocks=%u underruns=%u drops=%u loops=%u "
		    "read_errors=%u bytes=%llu",
		    status.output.blocks, status.output.underruns, status.output.drops,
		    status.loops, status.read_errors, (unsigned long long)status.bytes);
	if (audio_player_get_volume(&level) == 0) {
		shell_print(sh, "volume: %d", level);
	}
	return 0;
}

static int cmd_volume(const struct shell *sh, size_t argc, char **argv)
{
	int level;
	int ret = 0;

	if (argc == 2U) {
		long value = shell_strtol(argv[1], 10, &ret);

		if (ret || value < INT_MIN || value > INT_MAX) {
			shell_error(sh, "expected an integer volume level");
			return -EINVAL;
		}
		level = (int)value;
		ret = audio_player_set_volume(level);
	} else {
		ret = audio_player_get_volume(&level);
	}
	if (ret == -ENODATA) {
		shell_print(sh, "volume: codec default");
	} else if (ret) {
		shell_error(sh, "volume failed: %d", ret);
	} else {
		shell_print(sh, "volume: %d", level);
	}
	return ret;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
	aplay_cmds,
	SHELL_CMD_ARG(stop, NULL, "Stop current playback", cmd_stop, 1, 0),
	SHELL_CMD_ARG(status, NULL, "Show playback status", cmd_status, 1, 0),
	SHELL_CMD_ARG(volume, NULL, "Show or set codec volume: volume [level]", cmd_volume, 1, 1),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_ARG_REGISTER(aplay, &aplay_cmds,
		       "aplay <path> [loop]\nFormats: " AUDIO_FORMATS, cmd_play, 2, 1);
