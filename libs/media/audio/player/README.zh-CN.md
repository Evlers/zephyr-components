# 音频播放器

[English](README.md) | 简体中文

## 支持的音频格式

按文件头和音轨识别格式。表中配置项使用 `CONFIG_AUDIO_READER_` 前缀，读取器默认只开启 WAV。
文件播放器接受单声道和双声道，不重采样。设备须支持解码后的采样率。
[读取器文档](../reader/README.zh-CN.md) 列出了各格式的 PCM 输出和定位能力。

| 常见扩展名 | 容器或封装 | 音频编码 | 播放支持与限制 | 配置后缀 |
| --- | --- | --- | --- | --- |
| `.wav` | RIFF/WAVE | PCM / IEEE Float | 支持，整数 8/16/24/32 位，浮点 32/64 位 | `WAV` |
| `.mp3` | MPEG | MPEG-1/2/2.5 Layer III | 支持，CBR、VBR，需 C++14 或更新标准 | `MP3` |
| `.aac` | ADTS | AAC-LC | 支持，每帧一个原始数据块 | `ADTS` |
| `.m4a`, `.mp4` | MPEG-4 | AAC-LC | 支持，仅播放第一条 AAC 音轨 | `M4A` |
| `.flac` | FLAC | FLAC | 支持，原生 FLAC，完整播放默认校验可用的 MD5 | `FLAC` |
| `.ogg`, `.oga` | Ogg | Vorbis | 支持，保留原采样率 | `VORBIS` |
| `.opus`, `.ogg`, `.oga` | Ogg | Opus | 支持，解码输出 48 kHz | `OPUS` |
| `.wav` | RIFF/WAVE | ADPCM, A-law, μ-law | 不支持 | — |
| `.aac`, `.m4a` | ADTS, MPEG-4 | HE-AAC | 不支持 | — |
| `.m4a` | MPEG-4 | ALAC | 不支持 | — |
| `.ogg`, `.oga` | Ogg | FLAC, Speex | 不支持 | — |
| `.webm`, `.mka` | WebM, Matroska | Opus, Vorbis | 不支持 | — |
| `.wma` | ASF | WMA | 不支持 | — |
| `.ape` | Monkey’s Audio | APE | 不支持 | — |
| `.aif`, `.aiff` | AIFF | PCM | 不支持 | — |

- 浮点 WAV 转换需 `CONFIG_PCM_CONVERT_FLOAT`，64 位还需 `CONFIG_PCM_CONVERT_FLOAT64`。
  WAVE_FORMAT_EXTENSIBLE 整数有效位须高位对齐。声道掩码可省略，指定时限中置单声道或左右立体声。
- MP3 和 ADTS 可跳过开头的 ID3v2 标签。ADTS 跳过可选 CRC 字段，不校验 CRC。
  两种 AAC 封装均要求每帧 1024 个采样点。ADTS 的首尾编码填充会保留。
- MP4 须以 `ftyp` 开头，未分片且未加密。单个 AAC 压缩样本最多 8 KiB，支持简单单段编辑和前置静音。
- 链式 Ogg 各段须保持相同的输出采样率和声道数。

## 文件播放

启用 `CONFIG_AUDIO_READER`、所需格式和 `CONFIG_AUDIO_PLAYER`。文件服务
`CONFIG_AUDIO_PLAYER_FILE` 默认在具备文件系统、音频 codec 和抢占式线程支持时开启。
需要 `CONFIG_FILE_SYSTEM`、`CONFIG_AUDIO`、`CONFIG_AUDIO_CODEC` 和 `CONFIG_MULTITHREADING`。
读取器需要完整的 C 库并使用其堆。若用 `ZEPHYR_MODULES` 限制模块列表，
请保留目标架构和 C 库所需的模块，例如 CMSIS 和 Picolibc。
服务使用一个工作线程，一次播放一个文件。只需同步渲染时可关闭文件服务。

先挂载文件系统，再绑定实现 `AUDIO_DAI_TYPE_PCM` 的 Zephyr codec。
设备应支持配置、启动、停止、非阻塞写入，每个成功写入的块须按顺序回调一次。
缺少必要播放接口时，`audio_player_init()` 返回 `-ENOTSUP`，仍可绑定其他设备。
仅提供 I²C 控制、另走 I²S 数据的设备需自行接入输出端。

```c
#include <zephyr/media/audio/player.h>

int start_first_track(const struct device *codec, const char *path)
{
    int ret = audio_player_init(codec);

    return ret ? ret : audio_player_play(path, false);
}
```

在应用线程中绑定一次，之后直接调用 `audio_player_play()`。传入绝对路径，返回零表示请求已入队。
播放中再次提交返回 `-EBUSY`。`audio_player_status()` 的 `last_result` 始终指上一次已结束的请求，
包括打开、读取、输出或关闭错误。当前请求的结果要等 `busy` 变为假后再读取。

`audio_player_stop()` 最多等待清理三秒。从系统工作队列调用时只发出取消请求。
返回 `-EAGAIN` 时从其他线程等待空闲。不要从播放线程或 codec 回调中调用停止。
卸载、拔出或共享存储前必须确认播放器空闲。

同时开启 `CONFIG_SHELL` 和 `CONFIG_AUDIO_PLAYER_SHELL`（默认关闭）可用以下命令。
`aplay stop` 在取消尚未完成时返回 `-EAGAIN`，此时请用 `aplay status` 确认空闲。

```text
aplay <path> [loop]
aplay status
aplay volume [level]
aplay stop
```

## 输出与内存预算

- PCM 缓冲合计 `(CONFIG_AUDIO_PLAYER_PCM_BLOCKS + 2) × CONFIG_AUDIO_PLAYER_BLOCK_BYTES` 字节，
  含 PCM 数据块、静音块和转换块，队列另用每块 1 字节的索引。默认每块 4 KiB，8 块时共 40 KiB，16 块时共 72 KiB。
  块大小须为 32 的倍数。末块不足时补静音，短文件不会额外发送整块静音。
- `CONFIG_AUDIO_PLAYER_STACK_SIZE` 默认 8 KiB，启用 Vorbis 时为 32 KiB，Opus 为 64 KiB。
  另计读取器、解码器堆、文件系统及设备缓冲。缩小栈前用最长音频包验证。
  `CONFIG_AUDIO_PLAYER_PRIORITY` 按 Zephyr 优先级编号设置。
  若设置为 `CONFIG_NUM_PREEMPT_PRIORITIES`，工作线程使用最低应用优先级。
- `audio_player_set_volume()` 按 codec 原生范围调节全部输出声道，保留静音状态。
  缺少 `set_property` 或 `apply_properties` 时设置音量返回 `-ENOTSUP`，不写设备，仍可播放。
  重新配置设备后自动恢复设置。`audio_player_get_volume()` 返回播放器上次成功设置的值，
  首次设置前返回 `-ENODATA`。直接修改 codec 的音量不会同步到播放器。
- 缓冲默认保留到发送完成。仅在驱动同步复制整块数据时设置 `CONFIG_AUDIO_PLAYER_CODEC_COPIES`。
  `CONFIG_AUDIO_PLAYER_CODEC_SLOTS` 为驱动在完成回调前能接收的写入数，默认 1。
  借用模式至少预留一块供解码器填充，双槽时共需至少三块。
- 成功停止后驱动须释放借用缓冲，成功注销后不再调用旧回调。若清理失败，
  请求以错误结束。下次播放在复用 PCM 存储前重试清理，仍失败则返回错误。
- `CONFIG_AUDIO_PLAYER_DRAIN_MS` 默认 0。优先由驱动在停止时排空 FIFO。
  若设备只报告 DMA 完成且停止会立即截断尾音，可按设备延迟设置额外等待，仅用于自然结束。
- S16 使用 16 位字，S24 使用 32 位字的高 24 位，S32 使用完整 32 位字。
  `CONFIG_AUDIO_PLAYER_PCM_BIG_ENDIAN` 默认跟随 CPU 字节序，可按设备要求调整。
  采样率、位宽和块大小须在设备支持范围内。

## 最小文件播放配置

已有可挂载文件系统、可用 PCM 设备和抢占式线程的应用可从 WAV 开始。
另按硬件选择文件系统后端和设备驱动。

```conf
CONFIG_FILE_SYSTEM=y
CONFIG_AUDIO=y
CONFIG_AUDIO_CODEC=y
CONFIG_AUDIO_READER=y
CONFIG_AUDIO_READER_WAV=y
CONFIG_AUDIO_PLAYER=y
CONFIG_AUDIO_PLAYER_FILE=y
```

## 代码结构

`src/service.c` 接收请求并管理工作线程。`src/io/source.c` 管理文件和读取器，
`src/render.c` 处理转换与循环，`src/io/pcm_output.c` 负责预填充、设备回调及排空。
`src/shell.c` 仅在启用命令时编译。`tests/zephyr` 覆盖关闭 Shell 时的文件播放和启用模拟 Shell 时的命令解析。

## 填充输出块

`reader` 为已打开的读取器。以下示例保留输入声道数。播放期间保持会话和转换缓冲有效。

```c
#include <zephyr/media/audio/player.h>

struct audio_player player;
uint8_t scratch[1024];
struct audio_player_config config = {
    .output = audio_reader_get_info(reader)->pcm,
    .scratch = scratch,
    .scratch_size = sizeof(scratch),
};

config.output.format = PCM_S16_LE;
config.output.valid_bits = 16;
int rc = audio_player_render_init(&player, reader, &config);
```

初始化成功后，在线程中调用 `audio_player_render(&player, dst, capacity, &frames, &last)`。
容量和有效长度以帧为单位，输出缓冲至少需要 `capacity * player.frame_bytes` 字节。
固定块设备可在 `frames` 大于零时提交整个块，末块不足的部分已补静音。
即使末块恰好填满，也要根据 `last` 排空队列。空块或失败的块不可提交。

## 生命周期

- 初始化前设置 `config.loop` 即可在同一块中衔接下一轮。录音自身包含的静音仍会保留。
- 直通时无需转换缓冲。转换时需提供独立缓冲，至少容纳一帧输入，增大容量可减少读取次数。
- 暂停时停止取数并保留输出队列，恢复后继续取数。定位前先丢弃排队的旧数据，
  使用 `audio_player_seek()` 指定绝对帧位置，传零可回到开头。
  `player.rendered` 累计各轮和定位前后交付的有效帧数，未扣除设备延迟。
- 同一实例串行调用。需要中途停止时提供取消回调，阻塞式输入也应响应取消。
  读取、转换失败或取消后丢弃当前块并关闭读取器。播放器无需单独销毁或创建专用线程。
