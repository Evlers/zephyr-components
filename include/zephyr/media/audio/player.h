/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Asynchronous file playback and synchronous PCM rendering.
 */

#ifndef ZEPHYR_INCLUDE_MEDIA_AUDIO_PLAYER_H_
#define ZEPHYR_INCLUDE_MEDIA_AUDIO_PLAYER_H_

#include <zephyr/media/audio/reader.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(CONFIG_AUDIO_PLAYER_FILE)

struct device;

struct audio_player_output {
	int64_t elapsed_ms;
	uint32_t blocks;
	uint32_t underruns;
	uint32_t drops;
	bool finished;
};

struct audio_player_status {
	char path[CONFIG_AUDIO_PLAYER_PATH_MAX];
	uint32_t duration_ms;
	const char *format; /**< Static format label, NULL before successful open. */
	bool direct;
	struct pcm_stream_format input;
	uint64_t bytes; /**< Valid output bytes produced, excluding tail padding. */
	uint32_t loops;
	uint32_t read_errors;
	struct audio_player_output output;
	int last_result; /**< Last completed request, also while a new one is busy. */
	bool busy;
};

/**
 * @brief Initialize the file player with the default Zephyr filesystem.
 *
 * Call once from thread context. The player owns the codec stream and its
 * callbacks during playback.
 *
 * @param codec Output codec, valid for the lifetime of the application.
 *
 * @retval 0 Player ready.
 * @retval -EINVAL Missing device or device outside the audio codec API class.
 * @retval -ENODEV Codec is not ready.
 * @retval -ENOTSUP Codec lacks a required PCM playback operation.
 * @retval -EALREADY The player is already initialized.
 */
int audio_player_init(const struct device *codec);

/**
 * @brief Apply the codec output volume on all channels from thread context.
 *
 * Call while idle or playing. A successful setting persists across tracks.
 * Mute is a separate property.
 *
 * @param level Native codec level. The supported range depends on the driver.
 *
 * @retval 0 Level applied.
 * @retval -ENOTSUP Codec lacks volume setting or property application support.
 * @retval -ENODEV Player not initialized.
 * @return Negative codec error on failure.
 */
int audio_player_set_volume(int level);

/**
 * @brief Read the last volume applied by the player from thread context.
 *
 * Direct changes made outside the player are not tracked.
 *
 * @param[out] level Last successfully applied native codec level.
 *
 * @retval 0 Level available.
 * @retval -EINVAL Missing destination.
 * @retval -ENODEV Player not initialized.
 * @retval -ENODATA No level has been applied by the player.
 */
int audio_player_get_volume(int *level);

/**
 * @brief Queue one asynchronous file for playback from thread context.
 *
 * Keep the filesystem mounted from request acceptance until busy is false.
 * After a failed stop or callback removal the worker retries cleanup before
 * reusing PCM storage. A failed retry is reported in last_result.
 *
 * @param path Absolute Zephyr filesystem path, copied before return.
 * @param loop True to rewind without inserting silence between passes.
 *
 * @retval 0 Request accepted. Inspect last_result after completion.
 * @retval -ENODEV No codec has been bound.
 * @retval -EBUSY A playback request is in progress.
 * @retval -EINVAL Missing or relative path.
 * @retval -ENAMETOOLONG The path does not fit the request buffer.
 */
int audio_player_play(const char *path, bool loop);

/**
 * @brief Cancel playback and wait up to three seconds for worker cleanup.
 *
 * Call from thread context outside playback and codec callbacks.
 * On the system workqueue, cancellation is asynchronous so the queue
 * can complete the outstanding TX work. Wait for idle in another thread.
 * Check last_result after cleanup for file or device errors.
 *
 * @retval 0 Worker cleanup completed.
 * @retval -EALREADY Playback was idle.
 * @retval -EAGAIN Cancellation requested from the system workqueue or wait timed out.
 */
int audio_player_stop(void);

/**
 * @brief Snapshot the active or most recent file request from thread context.
 *
 * @param[out] status Destination for metadata and playback counters.
 */
void audio_player_status(struct audio_player_status *status);

#endif /* CONFIG_AUDIO_PLAYER_FILE */

struct audio_player_config {
	struct pcm_stream_format output;
	enum pcm_map map;
	bool loop;
	void *scratch; /**< Conversion storage, disjoint from input and output. */
	size_t scratch_size; /**< Bytes available for at least one input frame when converting. */
	bool (*cancelled)(void *ctx); /**< Optional nonblocking cancellation check. */
	void *ctx;
};

/** Caller-owned session. Treat fields as read-only after initialization. */
struct audio_player {
	struct audio_reader *reader;
	struct audio_player_config config;
	struct pcm_converter converter;
	size_t frame_bytes; /**< Output bytes per interleaved frame. */
	size_t chunk_frames;
	uint64_t rendered; /**< Valid frames delivered, excluding padding, across all passes. */
	uint32_t loops; /**< Restarts, excluding explicit seeks. */
	int error;
	bool direct; /**< Decoder writes directly to the output block. */
};

/**
 * @brief Start a playback session at the reader's current position.
 *
 * Serialize operations per instance and reserve the reader for the session.
 * The player allocates no memory. Keep borrowed resources valid until the
 * last call, then close the reader separately. Sample rates must match.
 *
 * @param[out] player Session storage.
 * @param reader Open audio reader.
 * @param config Output and loop settings copied on success.
 *
 * @retval 0 Ready to render.
 * @retval -EINVAL Invalid argument or PCM format.
 * @retval -ENOTSUP Unsupported conversion or planar output.
 * @retval -ENOBUFS Conversion storage cannot hold one input frame.
 */
int audio_player_render_init(struct audio_player *player, struct audio_reader *reader,
			     const struct audio_player_config *config);

/**
 * @brief Render one output block, joining loop boundaries without padding.
 *
 * Call from a worker that can block on the reader. A short final block is
 * padded with silence. At EOF no further output is written. Discard the
 * entire block on failure. Input, conversion and cancellation failures are
 * terminal for this session. Stop pulling blocks to suspend playback.
 *
 * @param[in,out] player Initialized session.
 * @param[out] dst Interleaved output with room for capacity frames.
 * @param capacity Positive block capacity in frames.
 * @param[out] frames Valid frames excluding padding, zero at EOF or on error.
 * @param[out] last True at non-looping EOF, including an exact final block.
 *
 * @retval 0 Block rendered or end of stream.
 * @retval -EINVAL Invalid arguments or block size.
 * @retval -ECANCELED Cancellation requested.
 * @return Other negative input or conversion error.
 */
int audio_player_render(struct audio_player *player, void *dst, size_t capacity,
			size_t *frames, bool *last);

/**
 * @brief Set the next input frame while retaining cumulative output counters.
 *
 * Flush queued output separately before resuming. All formats allow rewind.
 *
 * @param[in,out] player Initialized session.
 * @param frame Absolute frame offset within one pass.
 *
 * @retval 0 Position updated.
 * @retval -EINVAL Invalid session.
 * @retval -ENOTSUP Arbitrary positioning is unavailable.
 * @retval -ERANGE Position exceeds the stream length.
 * @return Other negative reader error.
 */
int audio_player_seek(struct audio_player *player, uint64_t frame);

#ifdef __cplusplus
}
#endif

#endif /* ZEPHYR_INCLUDE_MEDIA_AUDIO_PLAYER_H_ */
