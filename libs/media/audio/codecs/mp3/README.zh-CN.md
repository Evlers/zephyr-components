# 流式 MP3 解码器

[English](README.md) | 简体中文

启用 `CONFIG_CPP=y`、`CONFIG_STD_CPP17=y` 和 `CONFIG_MP3_DECODER=y`。C 应用包含
`<zephyr/media/audio/codecs/mp3.h>`。私有实现使用带定点 OpenCORE Layer III 解码器的 micro-mp3。
它可使用最小 C++ 运行库，不需要堆分配、异常或 RTTI。

## 输入与所有权

- 以任意大小的块提供原始 MPEG-1、MPEG-2 或 MPEG-2.5 Layer III 字节流。解析器在存在时
  处理帧同步、位储备、ID3 标签和 Xing/Info gapless 元数据。自由格式码率、Layer I/II、
  容器解复用、重采样和定位不在此 API 范围内。
- 每个流保留一个稳定的 `struct mp3_decoder`（24 KiB）。其中包含压缩输入余量、合成历史
  和流元数据。不共享全局流状态。重播或从错误恢复时重新初始化。
- 提供对齐的 PCM16 缓冲。`MP3_PCM_CAPACITY` 个元素（4608 字节）可容纳一个完整双声道
  帧；更小的缓冲最小可到两个元素。计数包含两个声道。解码器会保留待处理的合成步骤。
- 输入和输出不得重叠。每次调用都应重新提供尚未消费的后缀，即使已经给出首次格式指示。
  一次调用可以在不消耗输入的情况下输出 PCM。仅在整个文件结束时用零输入排空。格式变化
  返回 `-ENOTSUP`。非零 Xing/Info 帧数不包含元数据帧。若解码出的音频帧少于声明值，
  排空时返回 `-EBADMSG`（即使正好在帧边界结束）。没有该计数时，完整帧之间的 EOF 是
  合法的。声明帧数超过实际长度也会触发该错误。

## 调用顺序

```c
static struct mp3_decoder decoder;
static int16_t pcm[MP3_PCM_CAPACITY];

/* 在首次输入前或回退到文件头后调用。 */
mp3_decoder_init(&decoder);

/* 对每个输入块重复。最终排空时置 data = NULL，size = 0。 */
bool draining = size == 0;
while (size || draining) {
	struct mp3_result result;
	int rc = mp3_decoder_decode(&decoder, data, size, pcm,
				    MP3_PCM_CAPACITY, &result);

	if (rc == -ENODATA) {
		break;
	}
	if (rc < 0) {
		return rc;
	}
	if (result.consumed) {
		data += result.consumed;
		size -= result.consumed;
	}
	if (result.samples) {
		/* 复用 pcm 前先消费 result.samples 个 PCM16 值。 */
	}
}
```

版本和修改见[第三方说明](vendor/micro-mp3/README.md)。
