#include "rkmedia_ffmpeg_config.h"
#include "rkmedia_container.h"
#include "ffmpeg_audio_queue.h"
#include "ffmpeg_video_queue.h"
#include "rkmedia_module_function.h"
#include "rkmedia_assignment_manage.h"

// 高码流视频阻塞队列，存储 VENC 编码后的 H.264 1080p 数据
// 供 camera_venc_thread 写入、high_video_push_thread 读取
VIDEO_QUEUE * high_video_queue = NULL;

// 低码流视频阻塞队列，存储 VENC 编码后的 H.264 720p 数据
// 供 low_camera_venc_thread 写入、low_video_push_thread 读取
VIDEO_QUEUE * low_video_queue = NULL;

int main(int argc, char *argv[])
{
    // 检查命令行参数是否足够，需要 4 个业务参数
    if(argc < 5)
    {
        printf("Please Input ./rv1126_ffmpeg_main high_stream_type high_url_address low_stream_type low_url_address. Notice URL_TYPE: 0-->FLV  1-->TS\n");
        return -1;
    }

    // 解析高码流参数：封装协议类型（0=FLV/RTMP, 1=TS/SRT）
    int high_protocol_type = atoi(argv[1]);
    // 解析高码流参数：推流地址（如 rtmp://192.168.1.66:1935/live/01）
    char * high_network_address = argv[2];

    // 解析低码流参数：封装协议类型
    int low_protocol_type = atoi(argv[3]);
    // 解析低码流参数：推流地址（如 rtmp://192.168.1.66:1935/live/02）
    char * low_network_address = argv[4];

    // 创建高码流视频阻塞队列，内部初始化 mutex 和 condition
    high_video_queue = new VIDEO_QUEUE();
    // 创建低码流视频阻塞队列
    low_video_queue = new VIDEO_QUEUE();
    
    // 初始化所有 RKMedia 模块：VI、VENC(高码流)、RGA、VENC(低码流)
    // 并将各模块的通道 ID 存入全局容器，供后续绑定使用
    init_rkmedia_module_function();

    // 初始化 FFmpeg 推流上下文 → 绑定 RKMedia 通道 → 创建 5 个工作线程
    // 5 个线程：camera_venc_thread、get_rga_thread、low_camera_venc_thread、
    //           high_video_push_thread、low_video_push_thread
    init_rv1126_first_assignment(high_protocol_type, high_network_address, low_protocol_type, low_network_address);
    
    // 主线程进入休眠，所有采集和推流工作都在子线程中运行
    while (1)
    {
       sleep(20);
    }
    
    return 0;
}