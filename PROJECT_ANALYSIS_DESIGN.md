# RV1126 FFmpeg Network Project 分析与设计文档

本文档面向第一次接手本项目的开发者，尽量用“从零读项目”的方式说明：这个项目要解决什么问题、代码如何启动、各模块负责什么、音视频数据如何流动、怎么编译运行、当前能力边界在哪里，以及后续改造时应该优先处理哪些风险。

## 1. 项目一句话说明

这是一个运行在 Rockchip RV1126/RV1109 平台上的视频采集与网络推流程序：

- 使用 RKMedia 从摄像头采集 NV12 图像。
- 使用 RV1126 硬件 VENC 编码 H.264。
- 生成两路视频：
  - 高码流：1920x1080。
  - 低码流：1920x1080 经 RGA 缩放到 1280x720 后再编码。
- 使用交叉编译好的 FFmpeg 库把 H.264 裸编码数据封装成 FLV 或 MPEG-TS。
- 通过网络地址推流，README 中明确当前主要可用目标是 RTMP/FLV。

项目入口是 `rv1126_ffmpeg_main.cpp`。

## 2. 当前代码能力总览

| 能力 | 当前状态 | 代码依据 |
| --- | --- | --- |
| 高码流视频采集 | 已实现 | `VI(0) -> VENC(0)` |
| 低码流视频采集 | 已实现设计，代码可疑但主链路存在 | `VI(0) -> RGA(0) -> VENC(1)` |
| H.264 编码 | 已实现 | `RK_CODEC_TYPE_H264` |
| RTMP 推流 | 已实现意图，使用 `flv` muxer | `FLV_PROTOCOL=0` |
| MPEG-TS/SRT | 只做了 muxer 选择，README 说明 SRT 未完全搞定 | `TS_PROTOCOL=1` |
| 音频采集/编码 | 有结构体和队列，主链路未启用 | `#if 0` 包住 audio stream |
| OSD 叠加 | 有实验代码，当前未启用 | 大段 `#if 0` |
| ISP 初始化 | 有封装函数，但主流程未调用 | `init_all_isp_function()` 未进入主链路 |

## 3. 仓库目录与文件职责

项目根目录既放了业务代码，也放了交叉编译依赖。阅读时建议先忽略大体积三方库目录，优先看根目录源码。

### 3.1 业务源码

| 文件 | 作用 |
| --- | --- |
| `rv1126_ffmpeg_main.cpp` | 程序入口，解析命令行参数，创建视频队列，初始化 RKMedia 和推流任务 |
| `rkmedia_module_function.cpp/.h` | 组装 RKMedia 模块：VI、VENC、RGA、低码流 VENC |
| `rkmedia_module.cpp/.h` | 对 RKMedia API 的薄封装：系统初始化、VI/AI/VENC/AENC 创建 |
| `rkmedia_assignment_manage.cpp/.h` | 任务编排：初始化两路 FFmpeg 输出，绑定 RKMedia 通道，创建线程 |
| `rkmedia_data_process.cpp/.h` | 线程函数：取 VENC/RGA 数据、写视频队列、从队列取包并写 FFmpeg |
| `rkmedia_ffmpeg_config.cpp/.h` | FFmpeg 输出上下文、AVStream、AVCodecContext、AVPacket 初始化与释放 |
| `ffmpeg_video_queue.cpp/.h` | 视频包阻塞队列，pthread mutex + cond 实现 |
| `ffmpeg_audio_queue.cpp/.h` | 音频包阻塞队列，当前主流程未接入 |
| `rkmedia_container.cpp/.h` | 保存 VI/VENC/AI/AENC 通道 id 的全局容器 |
| `rv1126_isp_function.cpp/.h` | ISP 初始化封装 |
| `sample_common_isp.c`、`sample_common.h` | Rockchip ISP 示例封装 |
| `rkmedia_config_public.h` | 公共宏、基础配置结构体 |
| `Makefile` | 使用 RV1126 交叉编译器构建最终可执行文件 |

### 3.2 三方/平台依赖目录

| 目录 | 内容 |
| --- | --- |
| `include/` | RKMedia、RkAIQ、easymedia、FFmpeg 相关头文件 |
| `rv1126_lib/` | RV1126 平台库，如 easymedia、MPP、RGA、rkaiq 等 |
| `arm32_ffmpeg_srt/`、`opt/arm32_ffmpeg_srt/` | ARM 版 FFmpeg + SRT 相关库和工具 |
| `opt/arm_libsrt/` | ARM 版 SRT |
| `opt/arm_openssl/` | ARM 版 OpenSSL |
| `arm_libx264/`、`opt/arm_libx264/` | ARM 版 x264 |
| `opt/arm_opencv/` | ARM 版 OpenCV |
| `arm_sdl/`、`arm_sdl_ttf_install/`、`arm_freetype/` | OSD 字体/渲染实验相关依赖 |

## 4. 构建方式

### 4.1 编译命令

根目录执行：

```bash
make
```

Makefile 会调用固定路径下的交叉编译器：

```makefile
/opt/rv1126_rv1109_linux_sdk_v1.8.0_20210224/prebuilts/gcc/linux-x86/arm/gcc-arm-8.3-2019.03-x86_64-arm-linux-gnueabihf/bin/arm-linux-gnueabihf-g++
```

产物：

```text
rv1126_ffmpeg_main
```

### 4.2 编译依赖

必须满足：

- 编译机上存在 Makefile 指定的 RV1126/RV1109 交叉编译器。
- 当前仓库内的 ARM 依赖库路径保持不变。
- 目标板运行时能找到依赖的 `.so`，包括：
  - `libavformat`
  - `libavcodec`
  - `libavutil`
  - `libswresample`
  - `libsrt`
  - `libssl`
  - `libcrypto`
  - `libeasymedia`
  - `librockchip_mpp`
  - `librga`
  - `librkaiq`
  - `libx264`
  - `libSDL`
  - `libSDL_ttf`
  - `libfreetype`

## 5. 运行方式

程序要求 4 个业务参数：

```bash
./rv1126_ffmpeg_main high_stream_type high_url_address low_stream_type low_url_address
```

参数说明：

| 参数 | 含义 | 示例 |
| --- | --- | --- |
| `high_stream_type` | 高码流封装类型，`0=FLV`，`1=TS` | `0` |
| `high_url_address` | 高码流推流地址 | `rtmp://192.168.1.66:1935/live/01` |
| `low_stream_type` | 低码流封装类型，设计上应独立控制 | `0` |
| `low_url_address` | 低码流推流地址 | `rtmp://192.168.1.66:1935/live/02` |

RTMP 示例：

```bash
./rv1126_ffmpeg_main 0 rtmp://192.168.1.66:1935/live/01 0 rtmp://192.168.1.66:1935/live/02
```

TS/SRT 方向的示例需要根据 FFmpeg/SRT 服务端实际地址格式调整。README 已说明当前 SRT 未完全搞定，因此现阶段应优先验证 RTMP。

## 6. 总体架构

### 6.1 模块关系

```mermaid
flowchart TD
    Main[rv1126_ffmpeg_main.cpp] --> Queue[创建 high/low VIDEO_QUEUE]
    Main --> InitModule[init_rkmedia_module_function]
    Main --> Assignment[init_rv1126_first_assignment]

    InitModule --> RKSys[RK_MPI_SYS_Init]
    InitModule --> VI[VI 0: 1920x1080 NV12]
    InitModule --> VENC0[VENC 0: H.264 1080p]
    InitModule --> RGA[RGA 0: 1080p -> 720p]
    InitModule --> VENC1[VENC 1: H.264 720p]

    Assignment --> FFHigh[FFmpeg high output]
    Assignment --> FFLow[FFmpeg low output]
    Assignment --> BindHigh[Bind VI -> VENC0]
    Assignment --> BindRGA[Bind VI -> RGA]
    Assignment --> Threads[创建采集/推流线程]

    BindHigh --> T1[camera_venc_thread]
    BindRGA --> T2[get_rga_thread]
    T2 --> VENC1
    VENC1 --> T3[low_camera_venc_thread]

    T1 --> HighQ[high_video_queue]
    T3 --> LowQ[low_video_queue]
    HighQ --> THighPush[high_video_push_thread]
    LowQ --> TLowPush[low_video_push_thread]
    THighPush --> NetHigh[网络高码流]
    TLowPush --> NetLow[网络低码流]
```

### 6.2 数据流

高码流链路：

```text
Camera/ISP
  -> VI channel 0, NV12 1920x1080
  -> VENC channel 0, H.264 1920x1080
  -> camera_venc_thread
  -> high_video_queue
  -> high_video_push_thread
  -> FFmpeg muxer, flv/mpegts
  -> network URL
```

低码流链路：

```text
Camera/ISP
  -> VI channel 0, NV12 1920x1080
  -> RGA channel 0, scale/flip to NV12 1280x720
  -> get_rga_thread
  -> VENC channel 1, H.264 1280x720
  -> low_camera_venc_thread
  -> low_video_queue
  -> low_video_push_thread
  -> FFmpeg muxer, flv/mpegts
  -> network URL
```

## 7. 启动流程逐行拆解

### 7.1 `main`

入口文件：`rv1126_ffmpeg_main.cpp`

主要流程：

1. 检查参数数量，不足 4 个业务参数则退出。
2. 读取高码流协议类型和地址。
3. 读取低码流协议类型和地址。
4. 创建两个全局视频队列：
   - `high_video_queue`
   - `low_video_queue`
5. 调用 `init_rkmedia_module_function()` 初始化 RKMedia 模块。
6. 调用 `init_rv1126_first_assignment(...)` 创建推流任务。
7. 主线程进入 `while(1) sleep(20)`，让子线程持续运行。

注意：`init_rkmedia_ffmpeg_function()` 在 main 中被注释掉了，当前 FFmpeg 全局配置数组没有被主流程使用。

### 7.2 RKMedia 模块初始化

入口：`init_rkmedia_module_function()`

实际初始化内容：

| 模块 | 通道 | 参数 |
| --- | --- | --- |
| VI | `0` | `rkispp_scale0`，1920x1080，NV12，MMAP，buffer count 3 |
| 高码流 VENC | `0` | H.264 Baseline，1920x1080，CBR，GOP 25，25fps |
| RGA | `0` | 输入 1920x1080 NV12，输出 1280x720 NV12，`RGA_FLIP_H` |
| 低码流 VENC | `1` | H.264 Baseline，1280x720，CBR，GOP 30，25fps |

这里的关键是：`init_rkmedia_module_function()` 只创建模块，不绑定模块。绑定在 `init_rv1126_first_assignment()` 中完成。

### 7.3 推流任务初始化

入口：`init_rv1126_first_assignment(...)`

主要动作：

1. 分配并填充高码流 `RKMEDIA_FFMPEG_CONFIG`：
   - 1920x1080
   - H.264
   - AAC 字段存在但音频未启用
   - network address 来自参数
2. 调用 `init_rkmedia_ffmpeg_context()` 创建高码流输出上下文。
3. 分配并填充低码流 `RKMEDIA_FFMPEG_CONFIG`：
   - 1280x720
   - H.264
   - AAC 字段存在但音频未启用
   - network address 来自参数
4. 调用 `init_rkmedia_ffmpeg_context()` 创建低码流输出上下文。
5. 绑定：
   - `VI(0) -> VENC(0)`
   - `VI(0) -> RGA(0)`
6. 创建线程：
   - `camera_venc_thread`
   - `get_rga_thread`
   - `low_camera_venc_thread`
   - `high_video_push_thread`
   - `low_video_push_thread`

## 8. 线程模型

| 线程函数 | 生产/消费 | 作用 |
| --- | --- | --- |
| `camera_venc_thread` | 生产者 | 从 `VENC(0)` 阻塞取 H.264 数据，写入 `high_video_queue` |
| `get_rga_thread` | 中转者 | 从 `RGA(0)` 取缩放后帧，发送给 `VENC(1)` |
| `low_camera_venc_thread` | 生产者 | 从 `VENC(1)` 阻塞取 H.264 数据，写入 `low_video_queue` |
| `high_video_push_thread` | 消费者 | 从高码流队列取包，写入 FFmpeg 输出 |
| `low_video_push_thread` | 消费者 | 从低码流队列取包，写入 FFmpeg 输出 |

每个线程启动后都会 `pthread_detach(pthread_self())`，因此主线程不会 `join`，线程退出后的状态也不会被主线程感知。

## 9. FFmpeg 封装设计

### 9.1 输出封装选择

`init_rkmedia_ffmpeg_context()` 根据 `protocol_type` 选择 muxer：

| 协议类型 | 宏 | FFmpeg muxer | 常见用途 |
| --- | --- | --- | --- |
| `0` | `FLV_PROTOCOL` | `flv` | RTMP |
| `1` | `TS_PROTOCOL` | `mpegts` | UDP/SRT/TS 方向 |

### 9.2 视频流参数

`add_stream()` 为视频设置：

- `bit_rate = width * height * 3`
- `width/height` 来自高低码流配置。
- `r_frame_rate = 25/1`
- `time_base = 1/25`
- `gop_size = 25`
- `pix_fmt = AV_PIX_FMT_NV12`

### 9.3 重要实现特点

当前项目并不是让 FFmpeg 编码原始视频帧，而是：

1. RV1126 VENC 已经输出 H.264 码流。
2. 程序把这段 H.264 数据复制到 FFmpeg `AVPacket`。
3. FFmpeg 负责封装和网络写出。

这意味着 FFmpeg 这里更接近“muxer/remuxer”，不是完整编码器。代码里仍然调用了 `avcodec_find_encoder()` 和 `avcodec_open2()` 来初始化 codec context，这种写法可以工作但概念上不够纯粹；更标准的方式是给 `AVStream->codecpar` 明确填 H.264 参数，并处理 extradata/SPS/PPS、timebase、packet flags。

### 9.4 写包流程

高码流：

```text
high_video_push_thread
  -> deal_high_video_avpacket
  -> get_high_ffmpeg_video_avpacket
  -> high_video_queue->getVideoPacketQueue
  -> av_buffer_realloc
  -> memcpy H.264 data into AVPacket
  -> set pts
  -> av_packet_rescale_ts
  -> av_interleaved_write_frame
```

低码流同理，只是队列换成 `low_video_queue`。

## 10. 队列设计

视频队列类：`VIDEO_QUEUE`

内部结构：

- `std::queue<video_data_packet_t *> video_packet_queue`
- `pthread_mutex_t videoMutex`
- `pthread_cond_t videoCond`

入队：

```text
lock
push packet
cond broadcast
unlock
```

出队：

```text
lock
while queue empty:
    cond wait
front + pop
unlock
return packet
```

特点：

- 出队是阻塞式的，没数据时推流线程会睡在条件变量上。
- 当前没有队列长度上限。
- 每个视频包结构体内置 3MB buffer，若网络阻塞或推流端写出变慢，内存增长会很快。

音频队列 `AUDIO_QUEUE` 结构类似，但目前没有主链路使用它。

## 11. 容器设计

`rkmedia_container.cpp/.h` 用一个全局 `RV1126_ALL_CONTAINER` 保存各模块通道 id：

- `vi_containers`
- `ai_containers`
- `venc_containers`
- `aenc_containers`

理论用途：

1. 模块初始化时记录通道 id。
2. 任务编排时通过容器取出通道 id。
3. 避免硬编码通道号散落在业务流程里。

当前问题：

- `init_all_container_function()` 定义了 mutex 初始化和容器清零，但主流程未调用。
- 代码中仍有一些硬编码通道，例如低码流线程直接读取 `VENC(1)`。

## 12. 音频链路现状

代码里有音频相关结构：

- `RV1126_AI_CONFIG`
- `RV1126_AENC_CONFIG`
- `AUDIO_QUEUE`
- `audio_stream`
- `open_audio()`

但主流程没有完成以下步骤：

- 初始化 AI。
- 初始化 AENC。
- 绑定 `AI -> AENC`。
- 创建音频采集线程。
- 把 AENC 音频包写入 `AUDIO_QUEUE`。
- 在推流线程里按时间戳交错写入音频包和视频包。
- FFmpeg audio stream 初始化块被 `#if 0` 关闭。

因此，当前程序实际是“视频推流”，不是完整“音视频推流”。README 中“视频编码+音频编码”的描述更像项目目标或历史设计，和当前代码现状不完全一致。

## 13. OSD/水印现状

项目引入了 SDL、SDL_ttf、FreeType，并保留了将文字渲染成 bitmap 后设置到 VENC/RGA region 的代码。

当前状态：

- OSD 相关代码大多被 `#if 0` 包住。
- 默认不会显示时间戳或文字水印。
- 若后续恢复 OSD，要重点确认：
  - 字体文件路径，例如 `./fzlth.ttf`。
  - ARGB bitmap 的 stride、宽高 16 字节对齐。
  - VENC/RGA region id 是否冲突。
  - bitmap 内存释放。
  - 中文渲染需使用 `TTF_RenderUTF8_*`。

## 14. ISP 初始化现状

`rv1126_isp_function.cpp` 提供了：

```cpp
int init_all_isp_function()
{
    rk_aiq_working_mode_t hdr_mode = RK_AIQ_WORKING_MODE_NORMAL;
    SAMPLE_COMM_ISP_Init(hdr_mode, RK_FALSE);
    SAMPLE_COMM_ISP_Run();
    SAMPLE_COMM_ISP_SetFrameRate(30);
    return 0;
}
```

但主流程中没有调用它。

这意味着：

- 如果目标板已有外部脚本或系统服务初始化 ISP，程序可能仍能采集。
- 如果没有外部 ISP 初始化，VI 可能无法正常出图或图像参数不稳定。

建议后续明确运行环境：

- 若程序负责完整相机生命周期，应在 VI 初始化前调用 `init_all_isp_function()`，退出时调用 `SAMPLE_COMM_ISP_Stop()`。
- 若 ISP 由系统服务负责，应在 README/部署文档中写清楚依赖条件。

## 15. 当前代码中应优先关注的风险点

这些问题不是“风格建议”，而是可能导致运行异常、推流失败、内存暴涨或调试困难的点。

### 15.1 容器初始化函数未调用

`init_all_container_function()` 存在，但 `main()` 或 `init_rkmedia_module_function()` 没有调用。之后马上会使用：

- `set_vi_container`
- `set_venc_container`
- `get_vi_container`
- `get_venc_container`

这些函数内部会 lock `all_containers_mutex`。在 Linux/glibc 上静态零值 mutex 往往看起来能用，但依赖这种行为并不稳妥。建议在系统初始化早期显式调用。

### 15.2 低码流协议参数没有真正使用

`main()` 读取了：

```cpp
int low_protocol_type = atoi(argv[3]);
```

但 `init_rv1126_first_assignment()` 里低码流配置使用的是高码流的 `protocol_type`，而不是 `low_url_type`：

```cpp
low_ffmpeg_config->protocol_type = protocol_type;
```

结果：命令行传入的低码流协议类型不会生效。

### 15.3 低码流线程参数使用未初始化变量

`rkmedia_assignment_manage.cpp` 中声明了：

```cpp
MPP_CHN_S low_venc_channel;
```

但没有给 `low_venc_channel.s32ChnId` 赋值，就执行：

```cpp
low_venc_arg_params->vencId = low_venc_channel.s32ChnId;
```

虽然 `low_camera_venc_thread()` 里目前硬编码读取 `VENC(1)`，没有使用这个参数，但这会留下明显隐患：一旦后续改回使用参数，就可能读到随机通道号。

### 15.4 `network_addr` 拷贝没有补零和边界检查

当前写法：

```cpp
memcpy(ffmpeg_config->network_addr, network_address, strlen(network_address));
```

问题：

- 没有检查长度是否超过 `NETWORK_ADDR_LENGTH`。
- 没有写入 `\0`。
- `ffmpeg_config` 来自 `malloc`，未 `memset` 清零，字符串结尾可能是随机内存。

建议改成 `snprintf()` 或安全封装。

### 15.5 音频 stream 未初始化但释放时仍释放

FFmpeg 初始化里 audio stream 被 `#if 0` 关闭，但推流线程结束时仍调用：

```cpp
free_stream(ffmpeg_config.oc, &ffmpeg_config.audio_stream);
```

如果线程因为写包错误进入清理逻辑，`audio_stream.enc`、`audio_stream.packet` 可能是未初始化指针，有崩溃风险。

### 15.6 所有视频包都被标记成关键帧

`get_high_ffmpeg_video_avpacket()` 和 `get_low_ffmpeg_video_avpacket()` 都执行：

```cpp
pkt->flags |= AV_PKT_FLAG_KEY;
```

实际 H.264 只有 IDR 帧应标记关键帧。全部标关键帧可能影响播放器 seek、缓存策略、封装器判断和调试分析。

正确做法：

- 使用 `RK_MPI_MB_GetFlag(mb)` 判断 NALU/帧类型。
- 或解析 H.264 NAL unit type，只有 IDR 标 `AV_PKT_FLAG_KEY`。

### 15.7 队列无上限，网络抖动会导致内存增长

每个 `video_data_packet_t` 内部有 3MB buffer。假设高低码流都因为网络写出阻塞而堆积，内存会快速增长。

建议：

- 队列加最大长度。
- 满队列时按策略丢帧：
  - 优先丢非关键帧。
  - 或保留最新帧。
  - 或阻塞生产者，但要评估是否会反压到 RKMedia。

### 15.8 FFmpeg 返回值检查不完整

例如：

- `avcodec_open2()` 返回值没有检查。
- `av_packet_alloc()` 结果没有判空。
- `avformat_write_header()` 返回值没有检查。
- `av_interleaved_write_frame()` 失败后没有重连策略。

网络推流项目里，这些返回值直接关系到推流稳定性。

### 15.9 `add_stream()` 错误返回值语义不清

`add_stream()` 多个错误路径返回 `0`，但调用方用 `ret < 0` 判断错误。这样错误可能被当成成功继续执行。

建议统一：

- 成功返回 `0`。
- 失败返回负数，例如 `-1`。

### 15.10 高码流线程退出时销毁硬编码 VENC(0)

`camera_venc_thread()` 里销毁通道使用：

```cpp
RK_MPI_VENC_DestroyChn(0);
RK_MPI_VI_DisableChn(0, 0);
```

如果后续通道号可配置，应使用 `venc_arg.vencId`，并统一设计资源生命周期，避免某个线程退出时直接销毁共享的 VI。

## 16. 建议的后续改造路线

### 第一阶段：先把视频 RTMP 稳定下来

目标：确保双路视频 RTMP 能长时间稳定运行。

建议任务：

1. 显式调用 `init_all_container_function()`。
2. 修复 `low_protocol_type` 未使用问题。
3. 修复 `low_venc_channel` 未初始化问题。
4. `RKMEDIA_FFMPEG_CONFIG` 分配后 `memset` 清零。
5. 用 `snprintf()` 写入 `network_addr`。
6. 修复 `free_stream()` 对空指针不安全的问题。
7. 所有 FFmpeg/RKMedia API 加返回值检查。
8. 队列加长度上限和丢帧策略。
9. 正确设置关键帧 flag。
10. 明确是否由本程序初始化 ISP。

### 第二阶段：完善 SRT/MPEG-TS

目标：让 `TS_PROTOCOL=1` 不只是选择 `mpegts` muxer，而是真正稳定支持 SRT。

建议任务：

1. 确认 FFmpeg 是否启用 libsrt。
2. 明确 SRT URL 格式，例如 caller/listener 模式。
3. 给 `avio_open2()` 增加 SRT 参数字典。
4. 增加断线重连。
5. 增加写包超时和错误分类日志。
6. 用 `ffprobe` 或播放器验证 TS 时间戳连续性。

### 第三阶段：补齐音频

目标：实现真正的音视频同步推流。

建议任务：

1. 初始化 AI。
2. 初始化 AENC，选择 AAC 或平台支持的音频编码。
3. 绑定 `AI -> AENC`。
4. 创建音频采集线程。
5. 写入 `AUDIO_QUEUE`。
6. 打开 FFmpeg audio stream。
7. 正确设置音频 `pts/dts/duration/time_base`。
8. 推流线程内按时间戳交错写音视频。
9. 验证播放器端音视频同步。

### 第四阶段：配置化与工程化

目标：把硬编码参数变成可维护配置。

建议任务：

1. 把分辨率、帧率、码率、GOP、URL、协议放到配置文件。
2. 把通道 id 从硬编码改成配置或统一常量。
3. 增加日志等级。
4. 增加启动失败时的资源回收。
5. 增加 `make clean`。
6. 增加部署文档和运行脚本。

## 17. 推荐的目标设计

如果要把这个项目整理成更稳的工程，建议收敛成下面的设计。

### 17.1 配置对象

```cpp
struct StreamConfig {
    int stream_id;
    int width;
    int height;
    int fps;
    int gop;
    int bitrate;
    int protocol_type;
    char url[NETWORK_ADDR_LENGTH];
};

struct AppConfig {
    StreamConfig high;
    StreamConfig low;
    bool enable_audio;
    bool enable_isp;
};
```

### 17.2 模块生命周期

```text
App start
  -> parse config
  -> init signal handler
  -> init ISP if needed
  -> RK_MPI_SYS_Init
  -> create VI/RGA/VENC/AI/AENC
  -> bind modules
  -> create queues
  -> open FFmpeg outputs
  -> start worker threads
  -> monitor loop
  -> stop signal
  -> stop threads
  -> flush muxer
  -> unbind/destroy RKMedia modules
  -> stop ISP
  -> exit
```

### 17.3 推流线程建议

当前高低码流各有一套类似函数。后续可统一成：

```cpp
struct PushThreadParam {
    VIDEO_QUEUE *queue;
    RKMEDIA_FFMPEG_CONFIG ffmpeg;
    int stream_id;
};
```

然后一个 `video_push_thread()` 同时支持高低码流，减少重复逻辑。

### 17.4 队列建议

建议将 `VIDEO_QUEUE` 改为支持：

- 最大长度。
- 当前长度查询。
- 关闭队列，唤醒所有等待线程。
- 超时出队。
- 满队列丢帧策略。

例如：

```text
put(packet):
  if queue.size >= max:
      drop according to policy
  push packet
  notify

get(timeout):
  wait until data or closed or timeout
```

## 18. 排障指南

### 18.1 程序启动后无画面

优先检查：

1. ISP 是否已初始化。
2. `CMOS_DEVICE_NAME` 是否正确，当前是 `rkispp_scale0`。
3. VI 分辨率是否匹配摄像头输出。
4. `RK_MPI_VI_EnableChn` 是否成功。
5. 目标板上 `/etc/iqfiles/` 是否存在匹配 sensor 的 IQ 文件。

### 18.2 高码流有画面，低码流无画面

优先检查：

1. `VI -> RGA` 是否 bind 成功。
2. RGA 输出参数是否正确。
3. `get_rga_thread()` 是否能取到 buffer。
4. `RK_MPI_SYS_SendMediaBuffer(RK_ID_VENC, 1, mb)` 是否成功。
5. `VENC(1)` 是否创建成功。

### 18.3 推流连接失败

优先检查：

1. URL 是否包含协议，例如 `rtmp://...`。
2. RTMP server 是否启动。
3. 目标板网络是否可达服务器。
4. `avio_open()` 返回值。
5. FFmpeg 是否支持对应协议。
6. 若是 SRT，确认 FFmpeg 编译参数和 SRT URL 参数。

### 18.4 播放器卡顿或延迟持续增长

优先检查：

1. 网络写出是否阻塞。
2. 队列长度是否持续增长。
3. 码率是否过高。
4. GOP 是否过长。
5. 是否全部帧错误标记为 key frame。
6. `pts/dts` 是否连续。

### 18.5 程序异常退出或段错误

优先检查：

1. audio stream 未初始化却被释放。
2. `malloc` 失败后仍继续解引用。
3. `network_addr` 未补零导致 FFmpeg 读取越界。
4. FFmpeg packet 分配失败。
5. 队列中 packet 生命周期是否重复释放。

## 19. 代码阅读顺序建议

第一次看项目，建议按这个顺序：

1. `README.md`：了解作者原始说明。
2. `Makefile`：了解目标平台和依赖。
3. `rv1126_ffmpeg_main.cpp`：看启动入口。
4. `rkmedia_module_function.cpp`：看 VI/VENC/RGA 如何创建。
5. `rkmedia_assignment_manage.cpp`：看模块如何绑定、线程如何启动。
6. `rkmedia_data_process.cpp`：看每个线程怎么搬运数据。
7. `rkmedia_ffmpeg_config.cpp`：看 FFmpeg 输出如何初始化。
8. `ffmpeg_video_queue.cpp`：看生产者消费者队列。
9. `rv1126_isp_function.cpp` 和 `sample_common_isp.c`：看 ISP 初始化能力。

## 20. 最小修复清单

如果只想先把项目变得更可靠，建议按下面顺序改：

1. 在 `main()` 初始化 RKMedia 模块前调用 `init_all_container_function()`。
2. `malloc(sizeof(RKMEDIA_FFMPEG_CONFIG))` 后立刻 `memset`。
3. 用 `snprintf(ffmpeg_config->network_addr, sizeof(...), "%s", network_address)`。
4. 低码流 `protocol_type` 改用 `low_url_type`。
5. 给 `low_venc_channel` 正确赋值，或删除这个变量并统一使用 `low_venc_container.venc_id`。
6. `free_stream()` 对 `ost == NULL`、`ost->enc == NULL`、`ost->packet == NULL` 做保护。
7. 推流线程结束时只释放已初始化的 stream。
8. FFmpeg/RKMedia 关键 API 返回值全部检查。
9. 队列加最大长度。
10. 正确判断并标记 H.264 关键帧。

## 21. 结论

这个项目的核心思路是清晰的：用 RV1126 的硬件媒体链路完成采集、缩放和 H.264 编码，再用 FFmpeg 负责网络封装推流。高低双码流的设计也比较直接，适合继续扩展成 RTMP/SRT 多协议推流器。

但按当前代码现状，它更像一个“能跑通视频链路的工程样例”，距离稳定产品还有几个关键缺口：音频没有接入、SRT 只完成了部分封装准备、线程退出和资源释放不完整、网络异常没有恢复机制、队列无上限、若干参数和指针初始化存在风险。

后续建议先把 RTMP 双路视频链路做稳，再逐步补 SRT、音频、配置化和监控日志。这样改动风险最小，也最容易验证每一步是否真的有效。
