rv1126_ffmpeg_main.cpp	程序入口，解析参数，创建队列，调用初始化
rkmedia_container.h/cpp	全局容器，存 VI/VENC/AI/AENC 通道 ID，多线程安全
rkmedia_module.h/cpp	RKMedia API 薄封装：rkmedia_vi_init/rkmedia_venc_init
rkmedia_module_function.cpp	组装具体参数：VI 1920×1080、VECN 高/低码流、RGA 缩放
rkmedia_assignment_manage.cpp	初始化 FFmpeg 推流上下文，绑定通道，创建 5 个线程
rkmedia_data_process.cpp	所有线程函数：采集 RGA/VENC 数据、推流
ffmpeg_video_queue.h/cpp	阻塞队列实现：mutex + cond 生产者-消费者模型
rkmedia_ffmpeg_config.h/cpp	FFmpeg AVFormatContext、AVStream、AVPacket 初始化



# YUV存储格式

Y 亮度分量 灰阶值  U 蓝色分量  V 红色分量
*YUV444* 是一种 4:4:4 色彩空间，每个像素点都有自己的 Y、U、V 值，每个值的范围是 0-255。
采集1920*1080视频大小 (1920*1080*8+1920*1080*8+1920*1080*8)/8/1024/1024=5.94M
每一帧图像大小和RGB大小差不多了，所以很少用

*YUV422* 是一种 4:2:2 色彩空间，每个像素点都有自己的 Y、U、V 值，每个值的范围是 0-255。
U,V分量以Y分量的一半进行采样
Y分量 = W*H   U分量 = W/2*H/2   V分量 = W/2*H/2
采集1920*1080视频大小 (1920*1080*8+(1920*1080)/2*8+(1920*1080)/2*8)/8/1024/1024=3.96M

*YUV420* 是一种 4:2:0 色彩空间，每个像素点都有自己的 Y、U、V 值，每个值的范围是 0-255。
可以理解为4个Y分量对应1个UV分量
Y分量 = W*H   U分量 = W/2*H/4   V分量 = W/2*H/4
采集1920*1080视频大小 (1920*1080*8+(1920*1080)/4*8+(1920*1080)/4*8)/8/1024/1024=2.97M


## Planar 平面格式
连续存储所有像素点，Y分量存储在最前面，U分量存储在中间，V分量存储在最后
换言之，三个数组存储三个分量，比如data[0]存储所有Y分量，data[1]存储所有U分量，data[2]存储所有V分量

## Packed 打包格式
所有像素点的YUV分量都是连续存储，并且所有数据都存储在data[0]里面

YUV420采样格式  打包格式：NV12、NV21、YV12、YU12
*NV12*：这种方式使用平面格式来存储数据，先存储Y分量、然后UV交替存储。
Y0 Y1 Y2 Y3 Y4 Y5 Y6 Y7 U0 V0...

NV21：这种方式使用平面格式来存储数据，先存储Y分量、然后VU交替存储。
Y0 Y1 Y2 Y3 Y4 Y5 Y6 Y7 V0 U0...

YV12：这种方式使用平面格式来存储数据，先存储Y分量、然后V分量、最后U分量。

YU12：这种方式使用平面格式来存储数据，先存储Y分量、然后U分量、最后V分量。

YUV422采样格式  打包格式：YUYV、UYVY、YUV422P
YUYV：采用打包方式存储，每个像素点采用Y分量存储，但是每隔一个像素点用UV分量采样。
Y0 U0 Y1 V0 Y2 U2 Y3 V2...

UYVY：U0 Y0 V0 Y1 U2 Y2 V2 Y3

YUV422P：采用平面方式存储，先存储所有的Y分量，然后存储所有的U分量，最后存储所有的V分量。
YO Y1 Y2 Y3 U0 U1 V0 V1

# 编码
## VCL
帧内预测压缩 I帧原理
帧间预测压缩 P、B帧原理
变换量化 为了让压缩的H264图像在网络传输中节省更多的码率，需要采用变换变量以及量化技术来消除图像信号中的相关性以及图像编码中的动态变换范围。变换编码的原理就是把图像时域信号变换成频域信号，在频域范围内，绝大部分信号集中在低频区域，相对时域信号，码率能够大幅度下降。
熵编码 视频数据以二进制的形式表现出来
## NAL
打包整个视频数据，并且以规定的形式处理。
三部分组成 StartCode(起始码 必须是 00 00 00 01)  NALU Header(NALU头)  NALU Payload(具体传输的视频内容)

# H264重点帧
| SPS | PPS | SEI | I帧 |
SEI帧可有可无

## GOP（Group of Pictures 图像组） 本质上是两个I帧的距离 一般设置为帧率的整倍数 通常越长压缩比更高，画面质量更好，因为中间P，B帧变多

# 码率
码率 = 视频数据大小 / 视频时长（秒）（kbps）
设置视频码率除了兼顾画面质量外，还要去看网络带宽情况，不能超过网络带宽。

## 码率控制模式
利用编码的一些特殊手段控制图像的压缩比例，使画面质量在不同场景中保持最优状态
### CBR 固定码率控制模式
网络推流
### VBR 可变码率控制模式
DVD，HD，蓝光
### AVBR 自适应码率控制模式
适用静止画面和运动画面频繁切换的场景

# RV1126采集摄像头数据并同时获取高分辨率和低分辨率码流流程
                                                初始化高分辨率VENC模块 -> VI模块绑定高分辨率VENC模块 -> 创建多线程获取高分辨率VENC数据并保存
CMOS摄像头 -> VI模块初始化 -> RGA模块图像初始化 -{
                                                初始化低分辩率VENC模块 -> VI模块绑定RGA模块 -> 多线程获取低分辨率RGA数据 -> 传输到低分辨率VENC模块 -> 创建多线程获取低分辨率VENC数据并保存

# QP调节
QP参数调节，指的是量化参数调节。它主要是来调节图像的细节，最终达到调节画面质量的作用。QP值和比特率成反比，QP值越小，码率(比特率)越高，画面质量越高。

CMOS摄像头 -> VI模块初始化 -> 量化QP的VENC模块初始化 -> 设置VENC模块的QP量化参数 -> 绑定VI模块和QP量化VENC模块 -> 多线程获取每一帧QP量化后VENC模块的数据

# OSD（屏幕菜单调节显示方式）
实现原理：视频信号处理、OSD图像的生成、OSD图像的叠加

# PCM数据（脉冲编码调制数据）
PCM数据是音频数据的一种，它是一种无损压缩的音频数据格式，它直接存储音频信号的原始值，不进行任何压缩。它由模拟型号经过采样、编码等步骤转换成标准的数字信号。
音视频模拟信号 -> 采样 -> 量化 -> 编码 -> PCM音频数字信号

*量化* 指在坐标轴上，把每一个离散数据进行数字化操作，换言之就是把采样到的点都按照数字化表示出来
*编码* 利用二进制把量化的值表示出来

PCM比特率 = 采样率 * 采样深度 * 声道数
PCM数据大小 = 采样率 * 采样深度 * 声道数 * 时长（秒）

# RV1126多线程获取音频编码AAC码流的流程
AI模块的初始化并使能 -> AENC模块的初始化 -> 绑定AI模块和AENC模块 -> 创建多线程获取AAC码流 -> 对每个AAC的码流添加adtsheader头部 -> 写入每一帧AAC的ES码流
fwrite(aac_header,1,7,aac_file);  //对每一帧AAC码流写入adts_header头部
fwrite(RK_MPI_MB_GetPtr(mb),1,RK_MPI_MB_GetSize(mb),acc_file);  //写入每一帧AAC的ES码流

# RV1126 FFMPEG多路码流监控项目
![alt text](image.png)

# FFMPEG
总控枢纽：AVFormatContext
输出格式：AVOutputFormat
流信息：AVStream
编解码器：AVCodec AVCodecContext
数据包：AVPacket
原始帧：AVFrame
IO操作：AVIOContext

## FFMPEG输出模块
1. 分配AVFormatContext输出的上下文结构体
2. 配置推流器编码参数和AVStream结构体
3. 设置对应的推流器编码器参数AVCodec
4. 根据编码器ID分配AVCodecContext结构体
5. 拷贝参数到AVStream编解码器
6. 打开IO文件
7. avformat_write_header()对头部进行初始化，输出模块头部进行初始化

## FLV流媒体复合流协议
非常适合网络传输
支持的网络传输协议有限：RTMP、HTTP-FLV
RTMP流媒体服务器主要是解析FLV的复合流信息。

## RTMP 实时消息传输协议 基于TCP
交互流程：握手 建立网络对话 建立网络流 播放

## RTMP消息协议
消息（Message）
消息块（Chunk） 弱网情况
消息分块（Msg） 弱弱网情况

## FFMPEG时间改概念
音视频合成本质上是各种时间转换的过程

tbr 帧率 通常和fps一致
tbn 视频流timebase(时间基)
tbc 视频流codec timebase ，一般为帧率的2倍

### 时间基 
视频timebase = {1,framerate}  fps = framerate   音频timebase = {1,采样率} 
flv封装的时间基{1,1000}  ts封装的{1,90000}

### 时间戳
PTS（显示时间戳） 视频pts = n*((1/timebase)/fps) n是第n帧视频帧  音频pts = n*((1/timebase)/num_pkt) n是第n帧音频帧   num_pkt = samplerate/nb_samples    nb_samples是采样个数（AAC默认1024）  samplerate是采样率

DTS（解码时间戳） 没有B帧情况下：DTS = PTS   存在B帧情况下：DTS = PTS + b_time  b_time是B帧的时长

### 时间转换
void av_packet_rescale_ts(AVPacket *pkt, AVRational tb_src, AVRational tb_dst);
第一个参数：AVPacket结构体指针
第二个参数：源时间基
第三个参数：目标时间基

视频H264时间基转换成MPEGTS时间基：
DST_VIDEO_PTS=VIDEO_PTS*VIDEO_TIME_BASE/DST_TIME_BASE

音频AAC时间基转换成FLV时间基：
DST_AUDIO_PTS=AUDIO_PTS*AUDIO_TIME_BASE/DST_TIME_BASE

# 低分辨率编码码流推流的流程
1. 初始化RKMEDIA_FFMPEG_CONFIG结构体
2. 调用init_rkmedia_ffmpeg_context设置1280*720推流器
3. 创建low_video_push_thread线程
4. 从LOW_VIDEO_QUEUE队列中获取视频帧数据
5. 每一帧AVPacket数据包的时间戳转换为flv封装的时间基
6. 利用FFMPEG的API推送每一帧视频数据到流媒体服务器


