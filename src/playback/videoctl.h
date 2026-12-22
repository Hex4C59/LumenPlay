/*
 * @file 	videoctl.h
 * @date 	2018/01/07 10:48
 *
 * @author 	itisyang
 * @Contact	itisyang@gmail.com
 *
 * @brief 	视频控制类
 * @note
 */
#ifndef VIDEOCTL_H
#define VIDEOCTL_H

#include "videoframe.h"

#include <QMutex>
#include <QObject>
#include <QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>

#include <SDL2/SDL_audio.h>

struct AudioParams;
struct AVChannelLayout;
struct AVFormatContext;
struct AVFrame;
struct AVRational;
struct AVStream;
struct Clock;
struct Frame;
struct PacketQueue;
struct VideoState;

//单例模式
class VideoCtl : public QObject
{
    Q_OBJECT

public:
    using FrameCallback = std::function<void(VideoFramePtr)>;

    static VideoCtl* GetInstance();
    static void Shutdown();
    static void ClearFrameCallback();
    ~VideoCtl();

    // 注册视频帧渲染回调（通常指向 VideoGLWidget::PresentFrame）
    void SetFrameCallback(FrameCallback callback);

	/**
	* @brief	开始播放
	*
	* @param	strFileName 文件完整路径
	* @return	true 成功 false 失败
	* @note
	*/
	bool StartPlay(QString strFileName);

    int audio_decode_frame(VideoState *is);
    void update_sample_display(VideoState *is, short *samples, int samples_size);
    void set_clock_at(Clock *c, double pts, int serial, double time);
    void sync_clock_to_slave(Clock *c, Clock *slave);

signals:
    void SigPlayMsg(QString strMsg);//< 错误信息
    void SigFrameDimensionsChanged(int nFrameWidth, int nFrameHeight); //<视频宽高发生变化

    void SigVideoTotalSeconds(int nSeconds);
    void SigVideoPlaySeconds(int nSeconds);

    void SigVideoVolume(double dPercent);
    void SigPauseStat(bool bPaused);

    void SigStopFinished();//停止播放完成

    void SigStartPlay(QString strFileName);

public:
    void OnPlaySeek(double dPercent);
    void OnPlayVolume(double dPercent);
    void OnSeekForward();
    void OnSeekBack();
    void OnAddVolume();
    void OnSubVolume();
    void OnPause();
    void OnStop();

private:
    explicit VideoCtl(QObject *parent = nullptr);
	/**
	 * @brief	初始化
	 *
	 * @return	true 成功 false 失败
	 * @note
	 */
    bool Init();

    // 播放控制和刷新循环
    void LoopThread(VideoState *CurStream);
    void do_exit(VideoState *is);
    void stream_seek(VideoState *is, int64_t pos, int64_t rel);
    void seek_chapter(VideoState *is, int incr);
    void stream_toggle_pause(VideoState *is);
    void toggle_pause(VideoState *is);
    void step_to_next_frame(VideoState *is);
    void UpdateVolume(int sign, double step);

    // 流管理和读取
    VideoState *stream_open(const char *filename);
    void stream_close(VideoState *is);
    int stream_component_open(VideoState *is, int stream_index);
    void stream_component_close(VideoState *is, int stream_index);
    void stream_cycle_channel(VideoState *is, int codec_type);
    int stream_has_enough_packets(AVStream *st, int stream_id, PacketQueue *queue);
    int is_realtime(AVFormatContext *s);
    void ReadThread(VideoState *CurStream);

    // 音频解码和输出
    int audio_thread(void *arg);
    int synchronize_audio(VideoState *is, int nb_samples);
    int audio_open(void* opaque, AVChannelLayout* wanted_channel_layout, int wanted_sample_rate, struct AudioParams* audio_hw_params);

    // 视频、字幕解码和帧输出
    int video_thread(void *arg);
    int subtitle_thread(void *arg);
    int get_video_frame(VideoState *is, AVFrame *frame);
    int queue_picture(VideoState *is, AVFrame *src_frame, double pts, double duration, int64_t pos, int serial);
    void video_refresh(void *opaque, double *remaining_time);
    void video_display(VideoState *is);
    void video_image_display(VideoState *is);

    // 时钟和音视频同步
    double get_clock(Clock *c);
    double get_clock_pts(Clock *c);
    void set_clock(Clock *c, double pts, int serial);
    void set_clock_speed(Clock *c, double speed);
    void init_clock(Clock *c, std::atomic<int> *queue_serial);
    int get_master_sync_type(VideoState *is);
    double get_master_clock(VideoState *is);
    void check_external_clock_speed(VideoState *is);
    double compute_target_delay(double delay, VideoState *is);
    double vp_duration(VideoState *is, Frame *vp, Frame *nextvp);
    void update_video_pts(VideoState *is, double pts, int64_t pos, int serial);

    static VideoCtl* m_pInstance; //< 单例指针

    bool m_bInited;	//< 初始化标志
    std::atomic<bool> m_bPlayLoop; //刷新循环标志

    QMutex m_streamMutex; //保护界面操作期间播放状态的生存期
    VideoState* m_CurStream;

    std::mutex m_frameCallbackMutex;
    FrameCallback m_frameCallback;

    SDL_AudioDeviceID audio_dev;

    int startup_volume;

    //播放刷新循环线程
    std::thread m_tPlayLoopThread;

    int m_nFrameW;
    int m_nFrameH;
};

#endif // VIDEOCTL_H
