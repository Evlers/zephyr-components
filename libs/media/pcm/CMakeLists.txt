# SPDX-License-Identifier: Apache-2.0

zephyr_library()
zephyr_library_sources(pcm_format.c)
zephyr_library_sources_ifdef(CONFIG_PCM_CONVERT pcm_convert.c)
zephyr_library_sources_ifdef(CONFIG_PCM_GAIN pcm_gain.c)
