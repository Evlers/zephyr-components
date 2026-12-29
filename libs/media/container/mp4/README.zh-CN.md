# 分页式 MP4 解复用器

[English](README.md) | 简体中文

启用 `CONFIG_MP4_DEMUX=y` 并包含 `<zephyr/media/container/mp4.h>`。解析器使用
`vendor/minimp4/` 中私有且打过补丁的 minimp4 副本，其来源和本地修改在该目录
中说明。数据源必须可定位（seek）且内容保持不变。提供一个回调，用于拷贝请求
的范围并在成功时返回 0，短读或失败时返回负 errno。本模块不依赖文件系统、
解码器、显示或线程。

每个会话持有一块固定的 24 KiB `union mp4_workspace`，其中包括 12 个 1 KiB
LRU 页和 6 KiB 解码器配置池，不需要堆。同一工作区上的调用必须串行化。在同一
工作区上打开另一个文件会使此前所有指针失效。底层数据源由调用方关闭。

1. 调用 `mp4_open` 读取轨道描述并登记各表所在范围。
2. 用 `mp4_track_get` 枚举轨道。AVC 轨道给出 SPS、PPS 和 NAL 长度前缀宽度；
   AAC 轨道给出解码器专用的 AudioSpecificConfig。音频采样条目中的声道数可能
   是占位值，应使用解码器配置初始化音频解码器。
3. 按解码顺序调用 `mp4_sample_get`，通过源回调读取指示的文件范围。DTS、PTS
   和时长使用轨道 timescale。简单编辑列表通过 `struct mp4_track` 的
   `movie_timescale`、`edit_start`（累计空编辑的呈现延迟，movie timescale
   计数）、`edit_media_time`（起始媒体时间，轨道 timescale 计数）和
   `edit_duration`（非空编辑段长度，movie timescale 计数）暴露，调用方可用这些
   字段把原始 PTS 映射到统一的影片呈现时间线。轨道可以省略 `edts`。存在时仅支持一个
   `elst`，允许在唯一的正常速率媒体段之前放置空编辑（media time 为 -1）。
   全空列表、多媒体段、不支持的速率或超过 128 字节的列表载荷（最多 10 条 v0
   或 6 条 v1 条目）返回 `-ENOTSUP`。重复容器、缺失列表或长度不符返回
   `-EBADMSG`。读取失败时保留回调返回的负错误码。
4. 使用 `mp4_seek_sync` 按 DTS 查找其之前的同步样本。缺少 `stss` 表示每个
   样本都是同步样本。使用 `mp4_page_reads` 统计页填充次数。

适配层以分页方式读取 `stsz`、`stco/co64`、`stsc`、`stts`、`ctts`（包括 v1
有符号偏移）、`stss` 以及简单的 `edts/elst` 编辑列表；在被请求时会按 `mdat`
校验样本范围。首次远距离 seek 可能扫描中间的游程记录，后续 seek 可复用稀疏
时间检查点；顺序读取会复用当前 chunk、时间戳游程和同步区间。I/O 错误会向上
传播，且不会推进样本游标。

支持的输入是经典未加密 MP4：最多 4 条轨道、8 个媒体数据范围和每条轨道一个
sample description。AVC 要求 `avc1` 且只有一组 SPS/PPS。不支持分片文件、
`stz2` 紧凑样本大小、多个 sample description 以及加密条目。文件系统偏移限制
由回调负责。

## 主机回归测试

在模块根目录下，使用支持 POSIX 扩展并启用断言（assertions）的 C11 编译器。
仅向 eager 实现传入可信的参考样本。

```sh
cc -std=gnu11 -O2 -Iinclude -Ilibs/media/container/mp4/vendor/minimp4 libs/media/container/mp4/*.c \
    libs/media/container/mp4/tests/compare.c -o /tmp/mp4-compare
/tmp/mp4-compare clip.mp4 long.mp4
```
