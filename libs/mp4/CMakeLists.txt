# SPDX-License-Identifier: Apache-2.0

zephyr_library()
zephyr_library_sources(mp4_open.c mp4_index.c)
zephyr_library_include_directories(vendor/minimp4)
