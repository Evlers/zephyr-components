# SPDX-License-Identifier: Apache-2.0

add_subdirectory_ifdef(CONFIG_MP4_DEMUX container/mp4)
add_subdirectory_ifdef(CONFIG_OGG container/ogg)

add_subdirectory_ifdef(CONFIG_PCM_FORMAT audio/pcm)
add_subdirectory_ifdef(CONFIG_WAV_PARSER audio/codecs/wav)
add_subdirectory_ifdef(CONFIG_AAC_DECODER audio/codecs/aac)
add_subdirectory_ifdef(CONFIG_MP3_DECODER audio/codecs/mp3)
add_subdirectory_ifdef(CONFIG_FLAC_DECODER audio/codecs/flac)
add_subdirectory_ifdef(CONFIG_VORBIS_DECODER audio/codecs/vorbis)
add_subdirectory_ifdef(CONFIG_OPUS audio/codecs/opus)
add_subdirectory_ifdef(CONFIG_OPUSFILE audio/codecs/opusfile)
add_subdirectory_ifdef(CONFIG_AUDIO_READER audio/reader)
add_subdirectory_ifdef(CONFIG_AUDIO_PLAYER audio/player)
