# 媒体库

[English](README.md) | 简体中文

各媒体库可单独启用。依赖项、内存需求与接口用法见各库文档。

| 库 | Kconfig | 公共头文件 | 文档 |
| --- | --- | --- | --- |
| `pcm/` | `CONFIG_PCM_CONVERT` | `<zephyr/media/pcm.h>` | [PCM 格式与转换](pcm/README.zh-CN.md) |
| `wav/` | `CONFIG_WAV_PARSER` | `<zephyr/media/wav.h>` | [WAV 解析器](wav/README.zh-CN.md) |
| `mp4/` | `CONFIG_MP4_DEMUX` | `<zephyr/media/mp4.h>` | [分页式 MP4 解复用器](mp4/README.zh-CN.md) |
| `aac/` | `CONFIG_AAC_DECODER` | `<zephyr/media/aac.h>` | [AAC-LC 解码器](aac/README.zh-CN.md) |
| `mp3/` | `CONFIG_MP3_DECODER` | `<zephyr/media/mp3.h>` | [流式 MP3 解码器](mp3/README.zh-CN.md) |
| `flac/` | `CONFIG_FLAC_DECODER` | `<zephyr/media/flac.h>` | [FLAC 解码器](flac/README.zh-CN.md) |
| `ogg/` | `CONFIG_OGG` | `<ogg/ogg.h>` | [libogg](ogg/README.zh-CN.md) |
| `vorbis/` | `CONFIG_VORBIS_DECODER` | `<tremor/ivorbisfile.h>` | [Tremor](vorbis/README.zh-CN.md) |
| `opus/` | `CONFIG_OPUS` | `<opus.h>` | [libopus](opus/README.zh-CN.md) |
| `opusfile/` | `CONFIG_OPUSFILE` | `<opusfile.h>` | [libopusfile](opusfile/README.zh-CN.md) |

`pcm/` 提供 PCM 格式描述、采样/声道转换和可选的增益斜坡（`CONFIG_PCM_GAIN`）；只需要
格式描述辅助函数时启用 `CONFIG_PCM_FORMAT` 即可。`wav/` 解析 RIFF/WAVE 元数据，
`mp4/` 提供 MP4 元数据、样本表、简单编辑列表字段和定位，`aac/` 将 MP4 原始 AAC-LC
访问单元解码为 PCM16、紧凑 PCM24 或分平面 float，`mp3/` 将原始 MPEG Layer III 流
解码为 PCM16。第三方代码及其来源记录在每个库的 `vendor/` 目录中。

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
