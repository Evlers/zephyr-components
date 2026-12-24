# zephyr-components

[English](README.md) | 简体中文

Zephyr 模块，提供可复用的库、协议栈和主机侧工具。

本模块不绑定任何 SoC、板级或产品。

## 目录

```text
zephyr-components/
├── zephyr/module.yml          # 模块名和构建入口
├── CMakeLists.txt             # 模块构建入口（仅 libs 和 protocols）
├── Kconfig                    # 模块 Kconfig 入口
├── include/                   # 公共头文件
├── libs/                      # 可复用库
│   └── media/                 # 媒体库（MP4 解封装、AAC 和 MP3 解码）
├── protocols/                 # 协议栈（各自带 Kconfig/CMake，按需启用）
└── tools/                     # 主机侧脚本，不参与固件构建
```

## 集成

在 `find_package(Zephyr)` 之前把模块加入构建，例如：

```cmake
list(APPEND EXTRA_ZEPHYR_MODULES "/path/to/zephyr-components")
```

## 媒体库

启用 `CONFIG_MP4_DEMUX` 后，可通过 `<zephyr/media/mp4.h>` 打开支持随机读取
的 MP4 数据源，获取 AVC 和 AAC 的轨道配置、样本位置、时间戳及简单编辑列表
字段。[MP4 解封装库](libs/media/mp4/README.md) 使用 24 KiB 固定工作区，索引按需分页读取。

启用 `CONFIG_CPP=y`、`CONFIG_STD_CPP17=y` 和 `CONFIG_MP3_DECODER=y` 后，可通过 `<zephyr/media/mp3.h>` 将 MP3 流解码为交错 PCM16。[MP3 解码库](libs/media/mp3/README.md) 使用 24 KiB 调用者存储和内置的 micro-mp3 定点实现。

启用 `CONFIG_AAC_DECODER` 后，可通过 `<zephyr/media/aac.h>` 将 MP4 原始
AAC-LC 访问单元解码为交错 16-bit PCM。解码器使用调用者提供的固定存储，
底层为 `libs/media/aac/vendor/backspin/` 中的 Apache-2.0 backspin AAC-LC 实现。

## 工具

`tools/` 仅存放主机侧脚本，不参与 Zephyr 固件构建，也不进入 Kconfig。
