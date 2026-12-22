/*
* @file 	state.h
* @date 	2018/03/25 22:13
*
* @author 	itisyang
* @Contact	itisyang@gmail.com
*
* @brief 	播放状态和同步参数
* @note
*/

#pragma once

#include "decoder.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

extern "C" {
#include <libavcodec/avfft.h>
#include <libavformat/avformat.h>
}

/* no AV sync correction is done if below the minimum AV sync threshold */
#define AV_SYNC_THRESHOLD_MIN 0.04
/* AV sync correction is done if above the maximum AV sync threshold */
#define AV_SYNC_THRESHOLD_MAX 0.1
/* If a frame duration is longer than this, it will not be duplicated to compensate AV sync */
#define AV_SYNC_FRAMEDUP_THRESHOLD 0.1
/* no AV correction is done if too big error */
#define AV_NOSYNC_THRESHOLD 10.0

/* we use about AUDIO_DIFF_AVG_NB A-V differences to make the average */
#define AUDIO_DIFF_AVG_NB   20

/* NOTE: the size must be big enough to compensate the hardware audio buffersize size */
/* TODO: We assume that a decoded and resampled frame fits into this buffer */
#define SAMPLE_ARRAY_SIZE (8 * 65536)

//音频参数
typedef struct AudioParams {
    int freq;
    AVChannelLayout ch_layout;
    enum AVSampleFormat fmt;
    int frame_size;
    int bytes_per_sec;
} AudioParams;

//时钟
typedef struct Clock {
    std::mutex mutex;
    double pts;           /* clock base */
    double pts_drift;     /* clock base minus time at which we updated the clock */
    double last_updated;
    double speed;
    std::atomic<int> serial{0}; /* clock is based on a packet with this serial */
    int paused;
    std::atomic<int> *queue_serial; /* pointer to the current packet queue serial, used for obsolete clock detection */
} Clock;

enum {
    AV_SYNC_AUDIO_MASTER, /* default choice */
    AV_SYNC_VIDEO_MASTER,
    AV_SYNC_EXTERNAL_CLOCK, /* synchronize to an external clock */
};

//视频状态，管理所有的视频信息及数据
typedef struct VideoState {
    std::thread read_tid; //读取线程
    AVInputFormat *iformat;
    std::atomic<int> abort_request{0}; //停止读取标志
    std::atomic<bool> streams_ready{false}; //媒体和解码器初始化完成
    int last_reported_seconds = -1;
    std::atomic<int> force_refresh{0};
    std::atomic<int> paused{0};
    int last_paused;
    int queue_attachments_req;
    std::mutex seek_mutex; //保护跳转请求与目标参数
    std::mutex pause_mutex; //保护暂停切换与时钟状态更新
    std::atomic<int> seek_req{0};
    int seek_flags;
    int64_t seek_pos;
    int64_t seek_rel;
    int read_pause_return;
    AVFormatContext *ic;
    int realtime;

    Clock audclk;
    Clock vidclk;
    Clock extclk;

    FrameQueue pictq;
    FrameQueue subpq;
    FrameQueue sampq;

    Decoder auddec;
    Decoder viddec;
    Decoder subdec;

    int audio_stream;

    int av_sync_type;

    double audio_clock;
    int audio_clock_serial;
    double audio_diff_cum; /* used for AV difference average computation */
    double audio_diff_avg_coef;
    double audio_diff_threshold;
    int audio_diff_avg_count;
    AVStream *audio_st;
    PacketQueue audioq;
    int audio_hw_buf_size;
    uint8_t *audio_buf;
    uint8_t *audio_buf1;
    unsigned int audio_buf_size; /* in bytes */
    unsigned int audio_buf1_size;
    int audio_buf_index; /* in bytes */
    int audio_write_buf_size;
    std::atomic<int> audio_volume{0};

    struct AudioParams audio_src;

    struct AudioParams audio_tgt;
    struct SwrContext *swr_ctx;
    int frame_drops_early;
    int frame_drops_late;

    int16_t sample_array[SAMPLE_ARRAY_SIZE];
    int sample_array_index;
    int last_i_start;
    RDFTContext *rdft;
    int rdft_bits;
    FFTSample *rdft_data;
    int xpos;
    double last_vis_time;

    std::vector<uint8_t> sub_rgba;
    int sub_width = 0;
    int sub_height = 0;

    int subtitle_stream;
    AVStream *subtitle_st;
    PacketQueue subtitleq;

    double frame_timer;
    double frame_last_returned_time;
    double frame_last_filter_delay;
    int video_stream;
    AVStream *video_st;
    PacketQueue videoq;
    double max_frame_duration;      // maximum duration of a frame - above this, we consider the jump a timestamp discontinuity
    struct SwsContext *img_convert_ctx;
    struct SwsContext *sub_convert_ctx;
    std::atomic<int> eof{0};

    char *filename;
    std::atomic<int> step{0};

    int last_video_stream, last_audio_stream, last_subtitle_stream;

    int infinite_buffer = -1;
    int64_t audio_callback_time = 0;

    SDL_cond *continue_read_thread;
} VideoState;
