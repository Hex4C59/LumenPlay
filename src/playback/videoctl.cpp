/*
 * @file 	videoctl.cpp
 * @date 	2018/01/21 12:15
 *
 * @author 	itisyang
 * @Contact	itisyang@gmail.com
 *
 * @brief 	视频控制类
 * @note
 */

#include "videoctl.h"

#include "state.h"

#include <cmath>
#include <mutex>

#include <SDL2/SDL.h>

extern "C" {
#include <libavdevice/avdevice.h>
#include <libavutil/time.h>
}

#pragma execution_character_set("utf-8")

/* Step size for volume control in dB */
#define SDL_VOLUME_STEP (0.75)

/* polls for possible required screen refresh at least this often, should be less than 1/fps */
#define REFRESH_RATE 0.01

VideoCtl::VideoCtl(QObject *parent) :
QObject(parent),
m_bInited(false),
m_bPlayLoop(false),
m_CurStream(nullptr),
audio_dev(0),
startup_volume(av_clip(SDL_MIX_MAXVOLUME * 30 / 100, 0, SDL_MIX_MAXVOLUME)),
m_nFrameW(0),
m_nFrameH(0)
{
    avdevice_register_all();
    //网络格式初始化
    avformat_network_init();
}

bool VideoCtl::Init()
{
    if (m_bInited == true)
    {
        return true;
    }

    // 仅初始化 SDL 音频与定时器子系统，视频渲染改由 Qt QOpenGLWidget 在主线程完成。
    if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER))
    {
        av_log(NULL, AV_LOG_FATAL, "Could not initialize SDL - %s\n", SDL_GetError());
        return false;
    }

    m_bInited = true;

    return true;
}

VideoCtl *VideoCtl::m_pInstance = nullptr;

static std::mutex g_videoctl_instance_mutex;

VideoCtl *VideoCtl::GetInstance()
{
    std::lock_guard<std::mutex> lock(g_videoctl_instance_mutex);
    if (!m_pInstance)
    {
        m_pInstance = new VideoCtl();
    }
    if (false == m_pInstance->Init())
    {
        return nullptr;
    }
    return m_pInstance;
}

void VideoCtl::Shutdown()
{
    VideoCtl *instance = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_videoctl_instance_mutex);
        instance = m_pInstance;
        m_pInstance = nullptr;
    }
    if (!instance)
        return;
    instance->m_bPlayLoop = false;
    if (instance->m_tPlayLoopThread.joinable())
        instance->m_tPlayLoopThread.join();
    delete instance;
}

VideoCtl::~VideoCtl()
{
    m_bPlayLoop = false;
    if (m_tPlayLoopThread.joinable())
        m_tPlayLoopThread.join();

    avformat_network_deinit();

    if (m_bInited)
    {
        SDL_Quit();
        m_bInited = false;
    }
}

void VideoCtl::ClearFrameCallback()
{
    std::lock_guard<std::mutex> lock(g_videoctl_instance_mutex);
    if (m_pInstance)
    {
        m_pInstance->SetFrameCallback(nullptr);
    }
}

void VideoCtl::SetFrameCallback(FrameCallback callback)
{
    std::lock_guard<std::mutex> lock(m_frameCallbackMutex);
    m_frameCallback = std::move(callback);
}

bool VideoCtl::StartPlay(QString strFileName)
{
    m_bPlayLoop = false;
    if (m_tPlayLoopThread.joinable())
        m_tPlayLoopThread.join();

    m_nFrameW = 0;
    m_nFrameH = 0;
    emit SigStartPlay(strFileName);

    //读线程可能立刻到达错误分支，停止标志必须在启动它之前设置。
    m_bPlayLoop = true;
    VideoState *is = stream_open(strFileName.toUtf8().constData());
    if (!is) {
        av_log(NULL, AV_LOG_FATAL, "Failed to initialize VideoState!\n");
        m_bPlayLoop = false;
        emit SigStopFinished();
        return false;
    }

    {
        QMutexLocker lock(&m_streamMutex);
        m_CurStream = is;
    }
    m_tPlayLoopThread = std::thread(&VideoCtl::LoopThread, this, is);
    return true;
}

void VideoCtl::do_exit(VideoState *is)
{
    {
        QMutexLocker lock(&m_streamMutex);
        m_CurStream = nullptr;
    }
    if (is)
        stream_close(is);

    emit SigStopFinished();
}

//播放刷新循环（不再调用 SDL_PumpEvents，彻底避免与 Qt 主事件循环冲突）
void VideoCtl::LoopThread(VideoState *cur_stream)
{
    double remaining_time = 0.0;
    while (m_bPlayLoop)
    {
        if (remaining_time > 0.0)
            av_usleep(static_cast<int64_t>(remaining_time * 1000000.0));
        remaining_time = REFRESH_RATE;
        if (!cur_stream->paused.load() || cur_stream->force_refresh.load())
            video_refresh(cur_stream, &remaining_time);
    }

    do_exit(cur_stream);
}

/* seek in the stream */
void VideoCtl::stream_seek(VideoState *is, int64_t pos, int64_t rel)
{
    std::lock_guard<std::mutex> lock(is->seek_mutex);
    if (!is->seek_req.load()) {
        is->seek_pos = pos;
        is->seek_rel = rel;
        is->seek_flags &= ~AVSEEK_FLAG_BYTE;
        is->seek_req.store(1);
        SDL_CondSignal(is->continue_read_thread);
    }
}

/* pause or resume the video */
void VideoCtl::stream_toggle_pause(VideoState *is)
{
    std::lock_guard<std::mutex> lock(is->pause_mutex);
    const int currently_paused = is->paused.load();
    if (currently_paused) {
        double vid_last_updated = 0.0;
        {
            std::lock_guard<std::mutex> vid_lock(is->vidclk.mutex);
            vid_last_updated = is->vidclk.last_updated;
            if (is->read_pause_return != AVERROR(ENOSYS)) {
                is->vidclk.paused = 0;
            }
        }
        is->frame_timer += av_gettime_relative() / 1000000.0 - vid_last_updated;
        set_clock(&is->vidclk, get_clock(&is->vidclk), is->vidclk.serial.load());
    }
    set_clock(&is->extclk, get_clock(&is->extclk), is->extclk.serial.load());
    const int next_paused = !currently_paused;
    {
        std::lock_guard<std::mutex> aud_lock(is->audclk.mutex);
        is->audclk.paused = next_paused;
    }
    {
        std::lock_guard<std::mutex> vid_lock(is->vidclk.mutex);
        is->vidclk.paused = next_paused;
    }
    {
        std::lock_guard<std::mutex> ext_lock(is->extclk.mutex);
        is->extclk.paused = next_paused;
    }
    is->paused.store(next_paused);
}

void VideoCtl::toggle_pause(VideoState *is)
{
    stream_toggle_pause(is);
    is->step.store(0);
}

void VideoCtl::step_to_next_frame(VideoState *is)
{
    /* if the stream is paused unpause it, then step */
    if (is->paused.load())
        stream_toggle_pause(is);
    is->step.store(1);
}

void VideoCtl::seek_chapter(VideoState *is, int incr)
{
    int64_t pos = get_master_clock(is) * AV_TIME_BASE;
    int i;

    if (!is->ic->nb_chapters)
        return;

    /* find the current chapter */
    for (i = 0; i < is->ic->nb_chapters; i++) {
        AVChapter *ch = is->ic->chapters[i];
        if (av_compare_ts(pos, /*AV_TIME_BASE_Q*/{ 1, AV_TIME_BASE }, ch->start, ch->time_base) < 0) {
            i--;
            break;
        }
    }

    i += incr;
    i = FFMAX(i, 0);
    if (i >= is->ic->nb_chapters)
        return;

    av_log(NULL, AV_LOG_VERBOSE, "Seeking to chapter %d.\n", i);
    stream_seek(is, av_rescale_q(is->ic->chapters[i]->start, is->ic->chapters[i]->time_base,
        /*AV_TIME_BASE_Q*/{ 1, AV_TIME_BASE }), 0);
}

void VideoCtl::OnPlaySeek(double dPercent)
{
    QMutexLocker lock(&m_streamMutex);
    if (!m_CurStream || !m_CurStream->streams_ready || m_CurStream->ic->duration <= 0)
    {
        return;
    }
    int64_t ts = dPercent * m_CurStream->ic->duration;
    if (m_CurStream->ic->start_time != AV_NOPTS_VALUE)
        ts += m_CurStream->ic->start_time;
    stream_seek(m_CurStream, ts, 0);
}

void VideoCtl::OnPlayVolume(double dPercent)
{
    QMutexLocker lock(&m_streamMutex);
    startup_volume = av_clip(static_cast<int>(std::lround(dPercent * SDL_MIX_MAXVOLUME)), 0, SDL_MIX_MAXVOLUME);
    if (m_CurStream == nullptr)
    {
        return;
    }
    m_CurStream->audio_volume.store(startup_volume);
}

void VideoCtl::OnSeekForward()
{
    QMutexLocker lock(&m_streamMutex);
    if (!m_CurStream || !m_CurStream->streams_ready)
    {
        return;
    }
    double incr = 5.0;
    double pos = get_master_clock(m_CurStream);
    if (std::isnan(pos)) {
        std::lock_guard<std::mutex> seek_lock(m_CurStream->seek_mutex);
        pos = (double)m_CurStream->seek_pos / AV_TIME_BASE;
    }
    pos += incr;
    if (m_CurStream->ic->start_time != AV_NOPTS_VALUE && pos < m_CurStream->ic->start_time / (double)AV_TIME_BASE)
        pos = m_CurStream->ic->start_time / (double)AV_TIME_BASE;
    stream_seek(m_CurStream, (int64_t)(pos * AV_TIME_BASE), (int64_t)(incr * AV_TIME_BASE));
}

void VideoCtl::OnSeekBack()
{
    QMutexLocker lock(&m_streamMutex);
    if (!m_CurStream || !m_CurStream->streams_ready)
    {
        return;
    }
    double incr = -5.0;
    double pos = get_master_clock(m_CurStream);
    if (std::isnan(pos)) {
        std::lock_guard<std::mutex> seek_lock(m_CurStream->seek_mutex);
        pos = (double)m_CurStream->seek_pos / AV_TIME_BASE;
    }
    pos += incr;
    if (m_CurStream->ic->start_time != AV_NOPTS_VALUE && pos < m_CurStream->ic->start_time / (double)AV_TIME_BASE)
        pos = m_CurStream->ic->start_time / (double)AV_TIME_BASE;
    stream_seek(m_CurStream, (int64_t)(pos * AV_TIME_BASE), (int64_t)(incr * AV_TIME_BASE));
}

void VideoCtl::UpdateVolume(int sign, double step)
{
    QMutexLocker lock(&m_streamMutex);
    if (m_CurStream == nullptr)
    {
        return;
    }
    const int cur_volume = m_CurStream->audio_volume.load();
    double volume_level = cur_volume ? (20 * log(cur_volume / (double)SDL_MIX_MAXVOLUME) / log(10)) : -1000.0;
    int new_volume = lrint(SDL_MIX_MAXVOLUME * pow(10.0, (volume_level + sign * step) / 20.0));
    const int clipped_volume = av_clip(cur_volume == new_volume ? (cur_volume + sign) : new_volume, 0, SDL_MIX_MAXVOLUME);
    m_CurStream->audio_volume.store(clipped_volume);
    startup_volume = clipped_volume;

    emit SigVideoVolume(clipped_volume * 1.0 / SDL_MIX_MAXVOLUME);
}

void VideoCtl::OnAddVolume()
{
    UpdateVolume(1, SDL_VOLUME_STEP);
}

void VideoCtl::OnSubVolume()
{
    UpdateVolume(-1, SDL_VOLUME_STEP);
}

void VideoCtl::OnPause()
{
    QMutexLocker lock(&m_streamMutex);
    if (!m_CurStream || !m_CurStream->streams_ready)
    {
        return;
    }
    toggle_pause(m_CurStream);
    emit SigPauseStat(m_CurStream->paused.load() != 0);
}

void VideoCtl::OnStop()
{
    m_bPlayLoop = false;
}
