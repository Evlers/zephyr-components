# SPDX-License-Identifier: Apache-2.0

zephyr_library()
zephyr_library_include_directories(.)
zephyr_library_sources(reader.c)
zephyr_library_sources_ifdef(CONFIG_AUDIO_READER_WAV formats/wav.c)
zephyr_library_sources_ifdef(CONFIG_AUDIO_READER_MP3 formats/mp3.c)
zephyr_library_sources_ifdef(CONFIG_AUDIO_READER_AAC formats/aac.c)
zephyr_library_sources_ifdef(CONFIG_AUDIO_READER_ADTS formats/adts.c)
zephyr_library_sources_ifdef(CONFIG_AUDIO_READER_M4A formats/m4a.c)
zephyr_library_sources_ifdef(CONFIG_AUDIO_READER_FLAC formats/flac.c)
zephyr_library_sources_ifdef(CONFIG_AUDIO_READER_OGG formats/ogg.c)
