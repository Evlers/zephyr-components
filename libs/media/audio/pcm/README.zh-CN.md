# PCM 流

[English](README.md) | 简体中文

包含 `<zephyr/media/audio/pcm.h>`。仅使用格式描述辅助函数时启用 `CONFIG_PCM_FORMAT`。
`CONFIG_PCM_CONVERT` 启用转换并选择 `CONFIG_PCM_FORMAT`；两者都不依赖文件系统、
音频设备或解码库。

一帧包含每个声道一个采样值。`pcm_frame_bytes()` 返回所有声道的总字节数。
`PCM_PLANAR` 时每个声道传一个指针；`PCM_INTERLEAVED` 时传一个指向整个流的指针。
输入和输出布局可以不同，输入和输出存储必须分开。帧数和容量均以帧为单位。转换是同步
且全有或全无的，调用方可在任意帧处切分输入。格式未变化时可跳过转换。

| 容器 | 每样本字节数 | 表示 |
| --- | ---: | --- |
| U8 | 1 | 偏移二进制，静音为 128 |
| S16 | 2 | 有符号整数 |
| S24_3 | 3 | 打包有符号整数 |
| S32 | 4 | 有符号整数，可包含一个字内的 24 个有效位 |
| F32 | 4 | IEEE binary32 |
| F64 | 8 | IEEE binary64 |

多字节格式支持两种字节序。有效位宽为 0 表示使用完整容器宽度。缩减精度的有符号整数
采用最高位对齐（低位补 0）或最低位对齐（符号扩展）。输入填充位被忽略。扬声器掩码为
0 表示顺序未指定。已知掩码不一致时不会静默重映射。采样率必须一致，不做重采样。

```c
struct pcm_stream_format in = {
        .format = PCM_S24_3LE, .channels = 2, .sample_rate = 48000,
};
struct pcm_stream_format out = in;
struct pcm_converter c;

out.format = PCM_S32_LE;
out.valid_bits = 24;
int rc = pcm_converter_init(&c, &in, &out, PCM_MAP_AUTO);
if (!rc) {
        const void *src[] = {packed};
        void *dst[] = {words};

        rc = pcm_convert_frames(&c, src, frames, dst, capacity_frames);
}
```

- `CONFIG_PCM_CHANNEL_CONVERT` 启用单声道复制、双声道平均、声道选择和左右声道交换。
  `PCM_MAP_AUTO` 且声道数相同时保持顺序。
- 整数转换按最接近值舍入（中点远离 0）并饱和。浮点转整数将非有限值映射为 0，并钳位到
  满量程。`CONFIG_PCM_CONVERT_FLOAT` 启用 binary32，同时启用
  `CONFIG_PCM_CONVERT_FLOAT64` 可支持 binary64。
- `CONFIG_PCM_GAIN` 启用原地线性增益斜坡，1.0 增益对应 65536。
- `CONFIG_PCM_DITHER` 允许整数降精度时使用三角分布（TPDF）抖动。初始化后将
  `dither_seed` 设为非零值以启用；跨块保持转换器状态以延续噪声序列。
