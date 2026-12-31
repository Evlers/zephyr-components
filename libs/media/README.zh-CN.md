# 媒体库

[English](README.md) | 简体中文

各媒体库可单独启用。依赖项、内存需求与接口用法见各库文档。

## 音频

| 库 | Kconfig | 公共头文件 | 文档 |
| --- | --- | --- | --- |
| `audio/player/` | `CONFIG_AUDIO_PLAYER` / `CONFIG_AUDIO_PLAYER_FILE` | `<zephyr/media/audio/player.h>` | [音频播放器](audio/player/README.zh-CN.md) |
| `audio/reader/` | `CONFIG_AUDIO_READER` | `<zephyr/media/audio/reader.h>` | [音频读取器](audio/reader/README.zh-CN.md) |
| `audio/pcm/` | `CONFIG_PCM_CONVERT` | `<zephyr/media/audio/pcm.h>` | [PCM 格式与转换](audio/pcm/README.zh-CN.md) |
| `audio/codecs/wav/` | `CONFIG_WAV_PARSER` | `<zephyr/media/audio/codecs/wav.h>` | [WAV 解析器](audio/codecs/wav/README.zh-CN.md) |
| `audio/codecs/aac/` | `CONFIG_AAC_DECODER` | `<zephyr/media/audio/codecs/aac.h>` | [AAC-LC 解码器](audio/codecs/aac/README.zh-CN.md) |
| `audio/codecs/mp3/` | `CONFIG_MP3_DECODER` | `<zephyr/media/audio/codecs/mp3.h>` | [流式 MP3 解码器](audio/codecs/mp3/README.zh-CN.md) |
| `audio/codecs/flac/` | `CONFIG_FLAC_DECODER` | `<zephyr/media/audio/codecs/flac.h>` | [FLAC 解码器](audio/codecs/flac/README.zh-CN.md) |
| `audio/codecs/vorbis/` | `CONFIG_VORBIS_DECODER` | `<tremor/ivorbisfile.h>` | [Tremor](audio/codecs/vorbis/README.zh-CN.md) |
| `audio/codecs/opus/` | `CONFIG_OPUS` | `<opus.h>` | [libopus](audio/codecs/opus/README.zh-CN.md) |
| `audio/codecs/opusfile/` | `CONFIG_OPUSFILE` | `<opusfile.h>` | [libopusfile](audio/codecs/opusfile/README.zh-CN.md) |

只需描述 PCM 格式时，启用 `CONFIG_PCM_FORMAT` 即可。采样和声道转换由
`CONFIG_PCM_CONVERT` 提供，增益控制可另启用 `CONFIG_PCM_GAIN`。

## 容器

| 库 | Kconfig | 公共头文件 | 文档 |
| --- | --- | --- | --- |
| `container/mp4/` | `CONFIG_MP4_DEMUX` | `<zephyr/media/container/mp4.h>` | [分页式 MP4 解复用器](container/mp4/README.zh-CN.md) |
| `container/ogg/` | `CONFIG_OGG` | `<ogg/ogg.h>` | [libogg](container/ogg/README.zh-CN.md) |

MP4 时间换算和音轨裁剪见 `<zephyr/media/container/mp4_timeline.h>`。
第三方源码与来源说明保留在各库的 `vendor/` 目录中。

## 主机回归测试

在模块根目录下运行 `python3 libs/media/tests/run.py`，需要 C11 和 C++17 主机编译器，
以及 PATH 中带 libmp3lame 的 FFmpeg。可用 `--ffmpeg PATH` 指定本地可执行文件。
Linux 下可加 `--sanitize` 启用 AddressSanitizer 和 UndefinedBehaviorSanitizer。

测试覆盖 PCM 转换、声道映射、增益、WAV 元数据和 AAC 输出精度。测试会生成临时 AAC、
MP3 和 MP4 样本，检查带索引和显式采样率、单/双声道交错解码结果与 FFmpeg 的对比
（SNR 高于 40 dB）、独立解码历史以及坏包后的恢复。MP3 覆盖分片输入、受限 PCM 容量、
VBR、标签、gapless 裁剪、大 Xing/Info 计数、部分帧与整帧截断、非法流、格式切换和
解码器复用。MP4 检查覆盖样本表、编辑列表时间、畸形 box 以及跨页读取失败。不需要任何
媒体文件。

FLAC 回归逐样本核对单声道、双声道和六声道 PCM，验证读取错误、截断、CRC 和可选的 MD5 校验。
