#include "videoctl.h"

#include "state.h"

#include <cmath>

extern "C" {
#include <libavutil/time.h>
}

#define EXTERNAL_CLOCK_MIN_FRAMES 2
#define EXTERNAL_CLOCK_MAX_FRAMES 10

/* external clock speed adjustment constants for realtime sources based on buffer fullness */
#define EXTERNAL_CLOCK_SPEED_MIN  0.900
#define EXTERNAL_CLOCK_SPEED_MAX  1.010
#define EXTERNAL_CLOCK_SPEED_STEP 0.001

double VideoCtl::get_clock(Clock *c)
{
    std::lock_guard<std::mutex> lock(c->mutex);
    if (c->queue_serial->load() != c->serial.load())
        return NAN;
    if (c->paused) {
        return c->pts;
    }
    else {
        double time = av_gettime_relative() / 1000000.0;
        return c->pts_drift + time - (time - c->last_updated) * (1.0 - c->speed);
    }
}

double VideoCtl::get_clock_pts(Clock *c)
{
    std::lock_guard<std::mutex> lock(c->mutex);
    return c->pts;
}

void VideoCtl::set_clock_at(Clock *c, double pts, int serial, double time)
{
    std::lock_guard<std::mutex> lock(c->mutex);
    c->pts = pts;
    c->last_updated = time;
    c->pts_drift = c->pts - time;
    c->serial.store(serial);
}

void VideoCtl::set_clock(Clock *c, double pts, int serial)
{
    double time = av_gettime_relative() / 1000000.0;
    set_clock_at(c, pts, serial, time);
}

void VideoCtl::set_clock_speed(Clock *c, double speed)
{
    std::lock_guard<std::mutex> lock(c->mutex);
    double time = av_gettime_relative() / 1000000.0;
    double cur_pts = NAN;
    if (c->queue_serial->load() == c->serial.load()) {
        cur_pts = c->paused ? c->pts : (c->pts_drift + time - (time - c->last_updated) * (1.0 - c->speed));
    }
    c->pts = cur_pts;
    c->last_updated = time;
    c->pts_drift = c->pts - time;
    c->speed = speed;
}

void VideoCtl::init_clock(Clock *c, std::atomic<int> *queue_serial)
{
    std::lock_guard<std::mutex> lock(c->mutex);
    double time = av_gettime_relative() / 1000000.0;
    c->speed = 1.0;
    c->paused = 0;
    c->queue_serial = queue_serial;
    c->pts = NAN;
    c->last_updated = time;
    c->pts_drift = c->pts - time;
    c->serial.store(-1);
}

void VideoCtl::sync_clock_to_slave(Clock *c, Clock *slave)
{
    double clock = get_clock(c);
    double slave_clock = get_clock(slave);
    if (!std::isnan(slave_clock) && (std::isnan(clock) || fabs(clock - slave_clock) > AV_NOSYNC_THRESHOLD))
        set_clock(c, slave_clock, slave->serial.load());
}

int VideoCtl::get_master_sync_type(VideoState *is) {
    if (is->av_sync_type == AV_SYNC_VIDEO_MASTER) {
        if (is->video_st)
            return AV_SYNC_VIDEO_MASTER;
        else
            return AV_SYNC_AUDIO_MASTER;
    }
    else if (is->av_sync_type == AV_SYNC_AUDIO_MASTER) {
        if (is->audio_st)
            return AV_SYNC_AUDIO_MASTER;
        else
            return AV_SYNC_EXTERNAL_CLOCK;
    }
    else {
        return AV_SYNC_EXTERNAL_CLOCK;
    }
}

/* get the current master clock value */
double VideoCtl::get_master_clock(VideoState *is)
{
    double val;

    switch (get_master_sync_type(is)) {
    case AV_SYNC_VIDEO_MASTER:
        val = get_clock(&is->vidclk);
        break;
    case AV_SYNC_AUDIO_MASTER:
        val = get_clock(&is->audclk);
        break;
    default:
        val = get_clock(&is->extclk);
        break;
    }
    return val;
}

void VideoCtl::check_external_clock_speed(VideoState *is) {
    double cur_speed = 1.0;
    {
        std::lock_guard<std::mutex> lock(is->extclk.mutex);
        cur_speed = is->extclk.speed;
    }
    if ((is->video_stream >= 0 && is->videoq.nb_packets.load() <= EXTERNAL_CLOCK_MIN_FRAMES) ||
        (is->audio_stream >= 0 && is->audioq.nb_packets.load() <= EXTERNAL_CLOCK_MIN_FRAMES)) {
        set_clock_speed(&is->extclk, FFMAX(EXTERNAL_CLOCK_SPEED_MIN, cur_speed - EXTERNAL_CLOCK_SPEED_STEP));
    }
    else if ((is->video_stream < 0 || is->videoq.nb_packets.load() > EXTERNAL_CLOCK_MAX_FRAMES) &&
        (is->audio_stream < 0 || is->audioq.nb_packets.load() > EXTERNAL_CLOCK_MAX_FRAMES)) {
        set_clock_speed(&is->extclk, FFMIN(EXTERNAL_CLOCK_SPEED_MAX, cur_speed + EXTERNAL_CLOCK_SPEED_STEP));
    }
    else {
        if (cur_speed != 1.0)
            set_clock_speed(&is->extclk, cur_speed + EXTERNAL_CLOCK_SPEED_STEP * (1.0 - cur_speed) / fabs(1.0 - cur_speed));
    }
}

double VideoCtl::compute_target_delay(double delay, VideoState *is)
{
    double sync_threshold, diff = 0;

    /* update delay to follow master synchronisation source */
    if (get_master_sync_type(is) != AV_SYNC_VIDEO_MASTER) {
        /* if video is slave, we try to correct big delays by
        duplicating or deleting a frame */
        diff = get_clock(&is->vidclk) - get_master_clock(is);

        /* skip or repeat frame. We take into account the
        delay to compute the threshold. I still don't know
        if it is the best guess */
        sync_threshold = FFMAX(AV_SYNC_THRESHOLD_MIN, FFMIN(AV_SYNC_THRESHOLD_MAX, delay));
        if (!std::isnan(diff) && fabs(diff) < is->max_frame_duration) {
            if (diff <= -sync_threshold)
                delay = FFMAX(0, delay + diff);
            else if (diff >= sync_threshold && delay > AV_SYNC_FRAMEDUP_THRESHOLD)
                delay = delay + diff;
            else if (diff >= sync_threshold)
                delay = 2 * delay;
        }
    }

    av_log(NULL, AV_LOG_TRACE, "video: delay=%0.3f A-V=%f\n",
        delay, -diff);

    return delay;
}

double VideoCtl::vp_duration(VideoState *is, Frame *vp, Frame *nextvp) {
    if (vp->serial == nextvp->serial) {
        double duration = nextvp->pts - vp->pts;
        if (std::isnan(duration) || duration <= 0 || duration > is->max_frame_duration)
            return vp->duration;
        else
            return duration;
    }
    else {
        return 0.0;
    }
}

void VideoCtl::update_video_pts(VideoState *is, double pts, int64_t pos, int serial) {
    /* update current video pts */
    set_clock(&is->vidclk, pts, serial);
    sync_clock_to_slave(&is->extclk, &is->vidclk);
}
