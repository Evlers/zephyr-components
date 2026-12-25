/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "pcm_priv.h"

int pcm_gain_ramp(const struct pcm_stream_format *fmt, void *const planes[], size_t frames,
		  int32_t first, int32_t last)
{
	struct pcm_type t;
	int rc = pcm_resolve(fmt, &t);

	if (rc) {
		return rc;
	}
	if (frames > INT32_MAX || frames > SIZE_MAX / pcm_frame_bytes(fmt)) {
		return -EOVERFLOW;
	}
	bool planar = fmt->layout == PCM_PLANAR;

	for (unsigned i = 0; i < (planar ? fmt->channels : 1U); i++) {
		if (!planes || !planes[i]) {
			return -EINVAL;
		}
	}
	for (size_t f = 0; f < frames; f++) {
		int64_t gain = frames == 1 ? last
					   : first + ((int64_t)last - first) * (int64_t)f /
							     (int64_t)(frames - 1);

		for (unsigned ch = 0; ch < fmt->channels; ch++) {
			uint8_t *p =
				planar ? (uint8_t *)planes[ch] + f * t.bytes
				       : (uint8_t *)planes[0] + (f * fmt->channels + ch) * t.bytes;

#ifdef CONFIG_PCM_CONVERT_FLOAT
			if (t.floating) {
				pcm_store_real(&t, p,
					       pcm_load_real(&t, p) * (gain / (pcm_real)65536.0f));
				continue;
			}
#endif
			pcm_store_int(&t, p, (pcm_load_int(&t, p) * gain) / 65536);
		}
	}
	return 0;
}
