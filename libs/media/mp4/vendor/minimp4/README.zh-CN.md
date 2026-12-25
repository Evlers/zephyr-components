# minimp4

[English](README.md) | 简体中文

取自 [lieff/minimp4](https://github.com/lieff/minimp4/blob/67a67d0c5cd96c12131c52c067fe0db2a4fd123f/minimp4.h)
提交 `67a67d0c5cd96c12131c52c067fe0db2a4fd123f`，按 CC0 发布。CC0 声明保留在
`minimp4.h` 顶部。换行规范化前的上游头文件 SHA-256 为
`083764985a2ce037134c6f24f645f76c36b26a5562901aa4a7546200a0231ed7`。

私有 `MP4D_PAGED` 构建省略复用器和 eager 样本表例程。它将校验过的 box 范围转发
给适配层，从会话获取轨道和解码器配置存储，并在范围畸形或解析不完整时拒绝继续。
它保留上游的 box 遍历器、轨道描述、AVC 参数集和 MPEG-4 解码器描述符。普通
eager 模式仍可供主机比较测试使用。

只有 `libs/media/mp4/mp4_open.c` 和 `libs/media/mp4/mp4_index.c` 构建固件实现。
应用包含 `<zephyr/media/mp4.h>`，并且不得将 eager 使用方与该私有实现混用。
