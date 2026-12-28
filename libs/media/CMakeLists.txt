# SPDX-License-Identifier: Apache-2.0

add_subdirectory_ifdef(CONFIG_MP4_DEMUX mp4)
add_subdirectory_ifdef(CONFIG_AAC_DECODER aac)
add_subdirectory_ifdef(CONFIG_MP3_DECODER mp3)
add_subdirectory_ifdef(CONFIG_FLAC_DECODER flac)
add_subdirectory_ifdef(CONFIG_WAV_PARSER wav)
add_subdirectory_ifdef(CONFIG_PCM_FORMAT pcm)
