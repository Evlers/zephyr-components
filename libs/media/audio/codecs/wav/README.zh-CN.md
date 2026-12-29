# RIFF/WAVE 解析器

[English](README.md) | 简体中文

启用 `CONFIG_WAV_PARSER` 并包含 `<zephyr/media/audio/codecs/wav.h>`。它选择 `CONFIG_PCM_FORMAT`
以提供流格式描述，但不会启用 `CONFIG_PCM_CONVERT`。调用方提供文件长度和精确随机读取
回调；该库不保存文件句柄或回调。

```c
struct wav_info info;
int rc = wav_parse(&info, read_at, context, length);
```

解析成功后从 `info.data_offset` 开始读取由 `info.data_size` 限定的完整帧。两个值均为
64 位字节计数。帧数为 `info.data_size / info.block_align`。声道掩码映射和将
`info.pcm` 转换到输出设备由调用方负责。

读取器支持无符号 PCM8、有符号 PCM16/24/32、IEEE float32/64，以及带匹配 PCM 或 float
GUID 的 WAVE_FORMAT_EXTENSIBLE。整数的有效位采用最高位对齐。未知 chunk 按 2 字节边界
补齐后跳过。解析器检查采样率、块对齐、声道掩码与声道数一致性、有效位宽和容器边界。
未知 RIFF 或 data 长度（UINT32_MAX）回退到提供的长度或 RIFF 边界。RF64、RIFX 和压缩
编码返回 `-ENOTSUP`。末尾不完整帧会被拒绝。读取错误原样向上传播。
