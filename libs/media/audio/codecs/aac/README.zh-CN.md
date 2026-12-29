# AAC-LC 解码器

[English](README.md) | 简体中文

启用 `CONFIG_AAC_DECODER` 并包含 `<zephyr/media/audio/codecs/aac.h>`。公共封装解析 MP4
`AudioSpecificConfig`，解码原始 AAC-LC 访问单元，并提供 PCM16、紧凑 PCM24 和分平面
float 三种解码入口。它不依赖文件系统、线程、显示、堆或 libm；无 FPU 的目标使用编译器
软浮点运算。

所有状态都位于调用方拥有的 `struct aac_decoder` 中：内置解码器状态、临时空间和 24 位
PCM 临时缓冲共约 39 KiB。仅支持 AAC-LC（audio object type 2）、1024 采样帧、
单声道或双声道，以及 13 种 ISO AAC 采样率（7350 到 96000 Hz）。调用方应确认输出设备
支持配置的采样率。解码器对畸形访问单元和声道不匹配返回负 errno。被拒绝的包会清除重叠
和噪声历史、保留配置并返回 0 个采样；失败的配置切换会保持之前的流不变。

每个访问单元选择一种调用方式。每次成功解码都会推进流状态。

- `aac_decoder_decode()` 保持原有的交错原生 int16 输出和截断行为。出错时不会修改调用方
  缓冲。
- `aac_decoder_decode_pcm24()` 返回借用的紧凑小端视图，每帧每声道 3 字节，在下一次
  解码器操作前有效。单声道只返回一个声道。失败时指针为 NULL。
- `aac_decoder_decode_planar()` 直接写入独立的原生 float 平面，每个平面 1024 个值。
  单声道允许右平面为 NULL。出错时丢弃输出。在 DSP 前使用此路径可避免中间整数量化。

公共类型强制 8 字节对齐。请按类型定义对象或提供满足对齐的存储。头文件中的解码器布局
已变化，更新后需重新编译调用方。

实现为 `vendor/backspin/` 下未修改的 Apache-2.0 backspin AAC-LC 解码器；来源见其
`README.md`、`LICENSE` 和 `NOTICE`。面向 Zephyr 的 API 实现在 `aac_decoder.c` 中。
