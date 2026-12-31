# SPDX-License-Identifier: Apache-2.0

zephyr_library()
zephyr_library_sources(src/render.c)
zephyr_library_sources_ifdef(CONFIG_AUDIO_PLAYER_FILE
  src/service.c
  src/io/source.c
  src/io/pcm_output.c
)
zephyr_library_sources_ifdef(CONFIG_AUDIO_PLAYER_SHELL src/shell.c)
