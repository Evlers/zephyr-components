# SPDX-License-Identifier: Apache-2.0

zephyr_library()
zephyr_library_sources(
	aac_decoder.c
	vendor/backspin/src/aac.c
	vendor/backspin/src/mpeg_pow43.c
)
zephyr_library_include_directories(
	vendor/backspin/include
	vendor/backspin/src
)
