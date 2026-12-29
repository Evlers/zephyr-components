# 音频读取器

[English](README.md) | 简体中文

启用 `CONFIG_AUDIO_READER` 后，引用 `<zephyr/media/audio/reader.h>` 即可同步读取
PCM 帧。默认支持 WAV，其他格式按需开启，对应的底层库会自动启用。

| CONFIG_AUDIO_READER_ 后缀 | 输入 | 交错 PCM 输出 | 定位 |
| --- | --- | --- | --- |
| WAV | RIFF/WAVE | 保留原整数或浮点格式 | 按帧定位 |
| MP3 | MPEG Layer III | 有符号 16 位 | 回到开头 |
| ADTS、M4A | ADTS 或普通 MP4 的第一条 AAC 音轨，限 AAC-LC | 紧凑小端 24 位或有符号 16 位 | 回到开头 |
| FLAC | 原生 FLAC | 有符号 32 位，有效位右对齐 | 回到开头 |
| VORBIS、OPUS | Ogg | 有符号 16 位，Opus 输出 48 kHz | 按帧定位 |

MP3 需要 C++14 或更新标准。启用 `CONFIG_AUDIO_READER_AAC_PCM16` 可直接输出 16 位。
FLAC 默认在读完时验证文件提供的 MD5。链式 Ogg 文件的各段须保持相同的 PCM 格式。
多声道沿用解码器的输出顺序，送到设备前应确认声道布局。

Opus 按 48 kHz 的帧序号定位。解码器保留或重建的历史状态会影响跳转后的部分采样值，
重复跳到同一帧也可能出现差异。需要与连续解码逐样本一致时，从头顺序解码后截取。

## 使用

内存输入见[代码示例](README.md#reading)。文件输入使用
`audio_reader_open(&r, read_at, ctx, size)`。回调按绝对字节偏移读满指定长度，
出错返回负 errno。调用方负责处理短读、取消和文件生命周期，关闭读取器前保持输入不变。

1. 用 `audio_reader_get_info(r)` 获取格式。每帧包含各声道的一个采样值，
   帧大小为 `pcm_frame_bytes(&info->pcm)`。总帧数为零表示长度未知。
2. `audio_reader_read()` 的容量和返回数量都以帧为单位。只消费实际返回的帧。
   末块可能刚好读满，可用 `audio_reader_eof(r)` 判断。读取失败时丢弃本次输出并关闭。
3. 用 `audio_reader_tell(r)` 查询下一帧位置，`audio_reader_seek(r, 0)` 回到开头。
   同一实例串行调用，结束后用 `audio_reader_close(r)` 释放。

读取器在 libc 堆上按实际格式分配一份状态。部分解码库另有动态缓冲，内存预算要考虑并发
实例数以及解码最大包所需的调用线程栈。位宽转换、循环、调度和设备输出由调用方负责。

安装 FFmpeg 后，在组件仓库根目录运行 `python3 libs/media/tests/run.py --sanitize` 验证读取接口。
