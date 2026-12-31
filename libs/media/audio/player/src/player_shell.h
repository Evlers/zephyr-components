/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AUDIO_PLAYER_SHELL_H_
#define AUDIO_PLAYER_SHELL_H_

#include <zephyr/media/audio/player.h>

/**
 * @brief Print the enabled formats and available commands.
 */
void player_shell_ready(void);

/**
 * @brief Report the file format from the playback worker.
 *
 * @param status Active session with metadata valid during this call.
 * @param loop True when playback repeats.
 */
void player_shell_started(const struct audio_player_status *status, bool loop);

/**
 * @brief Report final playback counters from the worker.
 *
 * @param ret Zero for success or cancellation, otherwise a negative errno.
 */
void player_shell_finished(int ret);

#endif /* AUDIO_PLAYER_SHELL_H_ */
