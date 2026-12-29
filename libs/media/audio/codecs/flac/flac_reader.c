/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <FLAC/stream_decoder.h>
#include <zephyr/media/audio/codecs/flac.h>

struct flac_reader {
	FLAC__StreamDecoder *decoder;
	flac_read_at_t read_at;
	void *ctx;
	uint64_t size;
	uint64_t offset;
	FLAC__uint64 boundary;
	FLAC__StreamMetadata_StreamInfo info;
	uint64_t decoded;
	int32_t *pcm;
	size_t capacity;
	size_t frames;
	int error;
	bool eof;
};

static FLAC__StreamDecoderReadStatus read_input(const FLAC__StreamDecoder *decoder,
					       FLAC__byte buffer[], size_t *bytes, void *ctx)
{
	struct flac_reader *r = ctx;
	uint64_t left = r->size - r->offset;

	(void)decoder;
	if (r->error || !*bytes) {
		*bytes = 0;
		return FLAC__STREAM_DECODER_READ_STATUS_ABORT;
	}
	if (!left) {
		*bytes = 0;
		return FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
	}
	if (*bytes > left) {
		*bytes = (size_t)left;
	}

	int rc = r->read_at(r->ctx, r->offset, buffer, *bytes);

	if (rc) {
		r->error = rc < 0 ? rc : -EIO;
		*bytes = 0;
		return FLAC__STREAM_DECODER_READ_STATUS_ABORT;
	}
	r->offset += *bytes;
	return FLAC__STREAM_DECODER_READ_STATUS_CONTINUE;
}

static FLAC__StreamDecoderTellStatus tell_input(const FLAC__StreamDecoder *decoder,
					       FLAC__uint64 *offset, void *ctx)
{
	const struct flac_reader *r = ctx;

	(void)decoder;
	*offset = r->offset;
	return FLAC__STREAM_DECODER_TELL_STATUS_OK;
}

static void metadata(const FLAC__StreamDecoder *decoder, const FLAC__StreamMetadata *block,
		     void *ctx)
{
	struct flac_reader *r = ctx;
	const FLAC__StreamMetadata_StreamInfo *s = &block->data.stream_info;

	(void)decoder;
	if (block->type != FLAC__METADATA_TYPE_STREAMINFO) {
		return;
	}
	if (r->info.sample_rate || block->length != FLAC__STREAM_METADATA_STREAMINFO_LENGTH ||
	    !s->sample_rate || !s->channels || s->channels > FLAC__MAX_CHANNELS ||
	    s->bits_per_sample < FLAC__MIN_BITS_PER_SAMPLE ||
	    s->bits_per_sample > FLAC__MAX_BITS_PER_SAMPLE ||
	    s->min_blocksize < FLAC__MIN_BLOCK_SIZE || s->max_blocksize < s->min_blocksize ||
	    (s->max_framesize && s->min_framesize > s->max_framesize)) {
		r->error = -EBADMSG;
		return;
	}
	r->info = *s;
}

static void stream_error(const FLAC__StreamDecoder *decoder, FLAC__StreamDecoderErrorStatus status,
			 void *ctx)
{
	struct flac_reader *r = ctx;

	(void)decoder;
	(void)status;
	/* libFLAC may resynchronize after damage. Never join across a lost frame. */
	if (!r->error) {
		r->error = -EBADMSG;
	}
}

static int save_block(struct flac_reader *r, const FLAC__FrameHeader *h,
		      const FLAC__int32 *const channels[])
{
	const FLAC__StreamMetadata_StreamInfo *s = &r->info;

	if (h->channels != s->channels || h->sample_rate != s->sample_rate ||
	    h->bits_per_sample != s->bits_per_sample) {
		return -ENOTSUP;
	}
	if (r->frames || !h->blocksize || h->blocksize > s->max_blocksize ||
	    h->number_type != FLAC__FRAME_NUMBER_TYPE_SAMPLE_NUMBER ||
	    h->number.sample_number != r->decoded ||
	    (s->total_samples && h->blocksize > s->total_samples - r->decoded)) {
		return -EBADMSG;
	}

	/* Frame headers bound this to 65535 samples per channel, at most eight channels. */
	size_t count = (size_t)h->blocksize * h->channels;

	if (count > r->capacity) {
		int32_t *samples = realloc(r->pcm, count * sizeof(*samples));

		if (!samples) {
			return -ENOMEM;
		}
		r->pcm = samples;
		r->capacity = count;
	}
	/* The planes belong to libFLAC only for the duration of this callback. */
	for (uint32_t c = 0; c < h->channels; ++c) {
		for (uint32_t i = 0; i < h->blocksize; ++i) {
			r->pcm[i * h->channels + c] = channels[c][i];
		}
	}
	r->frames = h->blocksize;
	return 0;
}

static FLAC__StreamDecoderWriteStatus write_pcm(const FLAC__StreamDecoder *decoder,
					       const FLAC__Frame *frame,
					       const FLAC__int32 *const channels[], void *ctx)
{
	struct flac_reader *r = ctx;

	(void)decoder;
	if (!r->error) {
		r->error = save_block(r, &frame->header, channels);
	}
	return r->error ? FLAC__STREAM_DECODER_WRITE_STATUS_ABORT :
			  FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

static int result(struct flac_reader *r, bool ok)
{
	if (!ok && !r->error) {
		FLAC__StreamDecoderState state = FLAC__stream_decoder_get_state(r->decoder);

		r->error = state == FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR ?
			   -ENOMEM : -EBADMSG;
	}
	return r->error;
}

void flac_reader_close(struct flac_reader *r)
{
	if (r) {
		if (r->decoder) {
			FLAC__stream_decoder_delete(r->decoder);
		}
		free(r->pcm);
		free(r);
	}
}

static int start(struct flac_reader *r, bool verify_md5)
{
	uint8_t header[8];

	if (r->size < sizeof(header) + FLAC__STREAM_METADATA_STREAMINFO_LENGTH) {
		return -EBADMSG;
	}
	int rc = r->read_at(r->ctx, 0, header, sizeof(header));

	if (rc) {
		return rc < 0 ? rc : -EIO;
	}
	if (memcmp(header, "fLaC", 4) || (header[4] & 0x7f) || header[5] || header[6] ||
	    header[7] != FLAC__STREAM_METADATA_STREAMINFO_LENGTH) {
		return -EBADMSG;
	}
	r->decoder = FLAC__stream_decoder_new();
	if (!r->decoder) {
		return -ENOMEM;
	}
	FLAC__stream_decoder_set_md5_checking(r->decoder, verify_md5);
	FLAC__StreamDecoderInitStatus status = FLAC__stream_decoder_init_stream(
		r->decoder, read_input, NULL, tell_input, NULL, NULL, write_pcm, metadata,
		stream_error, r);

	if (status != FLAC__STREAM_DECODER_INIT_STATUS_OK) {
		return status == FLAC__STREAM_DECODER_INIT_STATUS_MEMORY_ALLOCATION_ERROR ?
		       -ENOMEM : -EINVAL;
	}
	rc = result(r, FLAC__stream_decoder_process_until_end_of_metadata(r->decoder));
	if (rc) {
		return rc;
	}
	if (!r->info.sample_rate ||
	    !FLAC__stream_decoder_get_decode_position(r->decoder, &r->boundary) ||
	    r->boundary > r->size) {
		return -EBADMSG;
	}
	return 0;
}

int flac_reader_open(struct flac_reader **out, flac_read_at_t read_at, void *ctx,
		     uint64_t size, bool verify_md5, struct flac_info *info)
{
	if (!out) {
		return -EINVAL;
	}
	*out = NULL;
	if (!read_at || !info) {
		return -EINVAL;
	}
	struct flac_reader *r = calloc(1, sizeof(*r));

	if (!r) {
		return -ENOMEM;
	}
	r->read_at = read_at;
	r->ctx = ctx;
	r->size = size;

	int rc = start(r, verify_md5);

	if (rc) {
		flac_reader_close(r);
		return rc;
	}
	*info = (struct flac_info){
		.total_frames = r->info.total_samples,
		.sample_rate = r->info.sample_rate,
		.channels = r->info.channels,
		.bits_per_sample = r->info.bits_per_sample,
	};
	*out = r;
	return 0;
}

int flac_reader_next(struct flac_reader *r, const int32_t **pcm, size_t *frames)
{
	if (!r || !pcm || !frames) {
		return -EINVAL;
	}
	*frames = 0;
	*pcm = NULL;
	if (r->error || r->eof) {
		return r->error;
	}

	r->frames = 0;
	int rc = result(r, FLAC__stream_decoder_process_single(r->decoder));

	if (rc) {
		return rc;
	}
	const FLAC__StreamMetadata_StreamInfo *s = &r->info;

	if (!r->frames) {
		bool complete = FLAC__stream_decoder_get_state(r->decoder) ==
				FLAC__STREAM_DECODER_END_OF_STREAM;

		if (!FLAC__stream_decoder_finish(r->decoder) || !complete ||
		    r->boundary != r->size || (s->total_samples && s->total_samples != r->decoded)) {
			r->error = -EBADMSG;
		}
		r->eof = true;
		return r->error;
	}

	/* Account for libFLAC's read-ahead when validating encoded frame sizes. */
	FLAC__uint64 end;

	if (!FLAC__stream_decoder_get_decode_position(r->decoder, &end) ||
	    end <= r->boundary || end > r->size || end - r->boundary < s->min_framesize ||
	    (s->max_framesize && end - r->boundary > s->max_framesize) ||
	    (r->frames < s->min_blocksize && end != r->size)) {
		r->error = -EBADMSG;
		return r->error;
	}
	r->decoded += r->frames;
	r->boundary = end;
	*pcm = r->pcm;
	*frames = r->frames;
	return 0;
}
