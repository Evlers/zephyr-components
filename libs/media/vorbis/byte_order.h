/*
 * Copyright (c) 2026 Evlers
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Tremor misc.h selects the high word of a 64-bit product by byte order. */
#include <sys/types.h>

#ifndef LITTLE_ENDIAN
#define LITTLE_ENDIAN 1234
#endif
#ifndef BIG_ENDIAN
#define BIG_ENDIAN 4321
#endif
#ifndef BYTE_ORDER
#ifdef CONFIG_BIG_ENDIAN
#define BYTE_ORDER BIG_ENDIAN
#else
#define BYTE_ORDER LITTLE_ENDIAN
#endif
#endif

#ifdef CONFIG_BIG_ENDIAN
_Static_assert(BYTE_ORDER == BIG_ENDIAN, "Tremor byte order mismatch");
#else
_Static_assert(BYTE_ORDER == LITTLE_ENDIAN, "Tremor byte order mismatch");
#endif
