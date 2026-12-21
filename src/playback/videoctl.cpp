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
screen_width(0),
screen_height(0),
startup_volume(av_clip(SDL_MIX_MAXVOLUME * 30 / 100, 0, SDL_MIX_MAXVOLUME)),
renderer(nullptr),
window(nullptr),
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

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER))
    {
        av_log(NULL, AV_LOG_FATAL, "Could not initialize SDL - %s\n", SDL_GetError());
        av_log(NULL, AV_LOG_FATAL, "(Did you set the DISPLAY variable?)\n");
        return false;
    }
    SDL_EventState(SDL_SYSWMEVENT, SDL_IGNORE);
    SDL_EventState(SDL_USEREVENT, SDL_IGNORE);

    m_bInited = true;

    return true;
}

VideoCtl *VideoCtl::m_pInstance = new VideoCtl();

VideoCtl *VideoCtl::GetInstance()
{
    if (false == m_pInstance->Init())
    {
        return nullptr;
    }
    return m_pInstance;
}

void VideoCtl::Shutdown()
{
    if (!m_pInstance)
        return;
    m_pInstance->m_bPlayLoop = false;
    if (m_pInstance->m_tPlayLoopThread.joinable())
        m_pInstance->m_tPlayLoopThread.join();
}

VideoCtl::~VideoCtl()
{
    m_bPlayLoop = false;
    if (m_tPlayLoopThread.joinable())
        m_tPlayLoopThread.join();

    avformat_network_deinit();

    SDL_Quit();
}

bool VideoCtl::StartPlay(QString strFileName, WId widPlayWid)
{
    m_bPlayLoop = false;
    if (m_tPlayLoopThread.joinable())
        m_tPlayLoopThread.join();

    play_wid = widPlayWid;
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
    if (renderer)
    {
        SDL_DestroyRenderer(renderer);
        renderer = nullptr;
    }

    if (window)
    {
        //释放 SDL 对原生窗口的包装，Qt 仍拥有窗口。
        SDL_DestroyWindow(window);
        window = nullptr;
    }

    emit SigStopFinished();
}

void VideoCtl::refresh_loop_wait_event(VideoState *is, SDL_Event *event) {
    double remaining_time = 0.0;
    SDL_PumpEvents();
    while (!SDL_PeepEvents(event, 1, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT) && m_bPlayLoop)
    {
        if (remaining_time > 0.0)
            av_usleep((int64_t)(remaining_time * 1000000.0));
        remaining_time = REFRESH_RATE;
        if (!is->paused || is->force_refresh)
            video_refresh(is, &remaining_time);
        SDL_PumpEvents();
    }
}

//播放控制循环
void VideoCtl::LoopThread(VideoState *cur_stream)
{
    while (m_bPlayLoop)
    {
        SDL_Event event{};
        refresh_loop_wait_event(cur_stream, &event);
        if (!m_bPlayLoop)
            break;

        switch (event.type) {
        case SDL_KEYDOWN:
            if (!cur_stream->streams_ready)
                break;
            switch (event.key.keysym.sym) {
            case SDLK_s: // S: Step to next frame
                step_to_next_frame(cur_stream);
                break;
            case SDLK_a:
                stream_cycle_channel(cur_stream, AVMEDIA_TYPE_AUDIO);
                break;
            case SDLK_v:
                stream_cycle_channel(cur_stream, AVMEDIA_TYPE_VIDEO);
                break;
            case SDLK_c:
                stream_cycle_channel(cur_stream, AVMEDIA_TYPE_VIDEO);
                stream_cycle_channel(cur_stream, AVMEDIA_TYPE_AUDIO);
                stream_cycle_channel(cur_stream, AVMEDIA_TYPE_SUBTITLE);
                break;
            case SDLK_t:
                stream_cycle_channel(cur_stream, AVMEDIA_TYPE_SUBTITLE);
                break;

            default:
                break;
            }
            break;
        case SDL_WINDOWEVENT:
            //窗口大小改变事件
            switch (event.window.event) {
            case SDL_WINDOWEVENT_RESIZED:
                screen_width = cur_stream->width = event.window.data1;
                screen_height = cur_stream->height = event.window.data2;
            case SDL_WINDOWEVENT_EXPOSED:
                cur_stream->force_refresh = 1;
            }
            break;
        case SDL_QUIT:
            m_bPlayLoop = false;
            break;
        default:
            break;
        }
    }

    do_exit(cur_stream);
}

/* seek in the stream */
void VideoCtl::stream_seek(VideoState *is, int64_t pos, int64_t rel)
{
    if (!is->seek_req) {
        is->seek_pos = pos;
        is->seek_rel = rel;
        is->seek_flags &= ~AVSEEK_FLAG_BYTE;
        is->seek_req = 1;
        SDL_CondSignal(is->continue_read_thread);
    }
}

/* pause or resume the video */
void VideoCtl::stream_toggle_pause(VideoState *is)
{
    if (is->paused) {
        is->frame_timer += av_gettime_relative() / 1000000.0 - is->vidclk.last_updated;
        if (is->read_pause_return != AVERROR(ENOSYS)) {
            is->vidclk.paused = 0;
        }
        set_clock(&is->vidclk, get_clock(&is->vidclk), is->vidclk.serial);
    }
    set_clock(&is->extclk, get_clock(&is->extclk), is->extclk.serial);
    is->paused = is->audclk.paused = is->vidclk.paused = is->extclk.paused = !is->paused;
}

void VideoCtl::toggle_pause(VideoState *is)
{
    stream_toggle_pause(is);
    is->step = 0;
}

void VideoCtl::step_to_next_frame(VideoState *is)
{
    /* if the stream is paused unpause it, then step */
    if (is->paused)
        stream_toggle_pause(is);
    is->step = 1;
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
    m_CurStream->audio_volume = startup_volume;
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
    if (std::isnan(pos))
        pos = (double)m_CurStream->seek_pos / AV_TIME_BASE;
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
    if (std::isnan(pos))
        pos = (double)m_CurStream->seek_pos / AV_TIME_BASE;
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
    double volume_level = m_CurStream->audio_volume ? (20 * log(m_CurStream->audio_volume / (double)SDL_MIX_MAXVOLUME) / log(10)) : -1000.0;
    int new_volume = lrint(SDL_MIX_MAXVOLUME * pow(10.0, (volume_level + sign * step) / 20.0));
    m_CurStream->audio_volume = av_clip(m_CurStream->audio_volume == new_volume ? (m_CurStream->audio_volume + sign) : new_volume, 0, SDL_MIX_MAXVOLUME);
    startup_volume = m_CurStream->audio_volume;

    emit SigVideoVolume(m_CurStream->audio_volume * 1.0 / SDL_MIX_MAXVOLUME);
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
    emit SigPauseStat(m_CurStream->paused);
}

void VideoCtl::OnStop()
{
    m_bPlayLoop = false;
}
