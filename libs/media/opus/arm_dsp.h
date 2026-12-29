/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* The upstream v5E helpers use ARM-state instructions, including SMULWB. */
#if defined(__GNUC__) && defined(__arm__) && !defined(__thumb__) && \
	(defined(__ARM_FEATURE_DSP) || defined(__ARM_ARCH_5TE__) || defined(__ARM_ARCH_5TEJ__))
#define OPUS_ARM_INLINE_ASM
#define OPUS_ARM_INLINE_EDSP
#endif
