#include "videoctl.h"

#include "state.h"

#include <climits>
#include <cmath>
#include <cstddef>
#include <cstring>

extern "C" {
#include <libavutil/time.h>
#include <libswscale/swscale.h>
}

static int framedrop = -1;

namespace {

void CopyPlane(const uint8_t *src, int linesize, int rowBytes, int rows, std::vector<uint8_t> &dst)
{
    dst.resize(static_cast<size_t>(rowBytes) * static_cast<size_t>(rows));
    for (int y = 0; y < rows; ++y) {
        std::memcpy(dst.data() + static_cast<size_t>(y) * static_cast<size_t>(rowBytes),
                    src + static_cast<ptrdiff_t>(y) * static_cast<ptrdiff_t>(linesize),
                    static_cast<size_t>(rowBytes));
    }
}

void ClearSubtitleRect(std::vector<uint8_t> &rgba, int canvasW, int canvasH, const AVSubtitleRect *rect)
{
    if (rgba.empty() || canvasW <= 0 || canvasH <= 0 || !rect) {
        return;
    }
    const int x0 = av_clip(rect->x, 0, canvasW);
    const int y0 = av_clip(rect->y, 0, canvasH);
    const int w = av_clip(rect->w, 0, canvasW - x0);
    const int h = av_clip(rect->h, 0, canvasH - y0);
    if (w <= 0 || h <= 0) {
        return;
    }
    const size_t stride = static_cast<size_t>(canvasW) * 4;
    const size_t clearBytes = static_cast<size_t>(w) * 4;
    for (int y = 0; y < h; ++y) {
        std::memset(rgba.data() + static_cast<size_t>(y0 + y) * stride + static_cast<size_t>(x0) * 4,
                    0, clearBytes);
    }
}

} // namespace

int VideoCtl::queue_picture(VideoState *is, AVFrame *src_frame, double pts, double duration, int64_t pos, int serial)
{
    Frame *vp;

    if (!(vp = frame_queue_peek_writable(&is->pictq)))
        return -1;

    vp->sar = src_frame->sample_aspect_ratio;
    vp->uploaded = 0;

    vp->width = src_frame->width;
    vp->height = src_frame->height;
    vp->format = src_frame->format;

    vp->pts = pts;
    vp->duration = duration;
    vp->pos = pos;
    vp->serial = serial;

    av_frame_move_ref(vp->frame, src_frame);
    frame_queue_push(&is->pictq);
    return 0;
}

//从视频队列中获取数据，并解码数据，得到可显示的视频帧
int VideoCtl::get_video_frame(VideoState *is, AVFrame *frame)
{
    int got_picture;

    if ((got_picture = decoder_decode_frame(&is->viddec, frame, NULL)) < 0)
        return -1;

    if (got_picture) {
        double dpts = NAN;

        if (frame->pts != AV_NOPTS_VALUE)
            dpts = av_q2d(is->video_st->time_base) * frame->pts;

        frame->sample_aspect_ratio = av_guess_sample_aspect_ratio(is->ic, is->video_st, frame);

        if (framedrop > 0 || (framedrop && get_master_sync_type(is) != AV_SYNC_VIDEO_MASTER)) {
            if (frame->pts != AV_NOPTS_VALUE) {
                double diff = dpts - get_master_clock(is);
                if (!isnan(diff) && fabs(diff) < AV_NOSYNC_THRESHOLD &&
                    diff - is->frame_last_filter_delay < 0 &&
                    is->viddec.pkt_serial == is->vidclk.serial &&
                    is->videoq.nb_packets) {
                    is->frame_drops_early++;
                    av_frame_unref(frame);
                    got_picture = 0;
                }
            }
        }
    }

    return got_picture;
}

//视频解码线程
int VideoCtl::video_thread(void *arg)
{
    VideoState *is = (VideoState *)arg;
    AVFrame *frame = av_frame_alloc();
    double pts;
    double duration;
    int ret;
    AVRational tb = is->video_st->time_base;
    AVRational frame_rate = av_guess_frame_rate(is->ic, is->video_st, NULL);

    if (!frame)
    {
        return AVERROR(ENOMEM);
    }

    //循环从队列中获取视频帧
    for (;;) {
        ret = get_video_frame(is, frame);
        if (ret < 0)
            goto the_end;
        if (!ret)
            continue;

        duration = (frame_rate.num && frame_rate.den ? av_q2d({ frame_rate.den, frame_rate.num }) : 0);
        pts = (frame->pts == AV_NOPTS_VALUE) ? NAN : frame->pts * av_q2d(tb);
        ret = queue_picture(is, frame, pts, duration, frame->pkt_pos, is->viddec.pkt_serial);
        av_frame_unref(frame);

        if (ret < 0)
            goto the_end;
    }
the_end:

    av_frame_free(&frame);
    return 0;
}

int VideoCtl::subtitle_thread(void *arg)
{
    VideoState *is = (VideoState *)arg;
    Frame *sp;
    int got_subtitle;
    double pts;

    for (;;) {
        if (!(sp = frame_queue_peek_writable(&is->subpq)))
            return 0;

        if ((got_subtitle = decoder_decode_frame(&is->subdec, NULL, &sp->sub)) < 0)
            break;

        pts = 0;

        if (got_subtitle && sp->sub.format == 0) {
            if (sp->sub.pts != AV_NOPTS_VALUE)
                pts = sp->sub.pts / (double)AV_TIME_BASE;
            sp->pts = pts;
            sp->serial = is->subdec.pkt_serial;
            sp->width = is->subdec.avctx->width;
            sp->height = is->subdec.avctx->height;
            sp->uploaded = 0;

            /* now we can update the picture count */
            frame_queue_push(&is->subpq);
        }
        else if (got_subtitle) {
            avsubtitle_free(&sp->sub);
        }
    }
    return 0;
}

/* called to display each frame */
void VideoCtl::video_refresh(void *opaque, double *remaining_time)
{
    VideoState *is = (VideoState *)opaque;
    if (!is->streams_ready)
        return;

    double time;

    Frame *sp, *sp2;

    if (!is->paused && get_master_sync_type(is) == AV_SYNC_EXTERNAL_CLOCK && is->realtime)
        check_external_clock_speed(is);

    if (is->video_st) {
    retry:
        if (frame_queue_nb_remaining(&is->pictq) == 0) {
            // nothing to do, no picture to display in the queue
        }
        else {
            double last_duration, duration, delay;
            Frame *vp, *lastvp;

            /* dequeue the picture */
            lastvp = frame_queue_peek_last(&is->pictq);
            vp = frame_queue_peek(&is->pictq);

            if (vp->serial != is->videoq.serial) {
                frame_queue_next(&is->pictq);
                goto retry;
            }

            if (lastvp->serial != vp->serial)
                is->frame_timer = av_gettime_relative() / 1000000.0;

            if (is->paused)
                goto display;

            /* compute nominal last_duration */
            last_duration = vp_duration(is, lastvp, vp);
            delay = compute_target_delay(last_duration, is);

            time = av_gettime_relative() / 1000000.0;
            if (time < is->frame_timer + delay) {
                *remaining_time = FFMIN(is->frame_timer + delay - time, *remaining_time);
                goto display;
            }

            is->frame_timer += delay;
            if (delay > 0 && time - is->frame_timer > AV_SYNC_THRESHOLD_MAX)
                is->frame_timer = time;

            SDL_LockMutex(is->pictq.mutex);
            if (!std::isnan(vp->pts))
                update_video_pts(is, vp->pts, vp->pos, vp->serial);
            SDL_UnlockMutex(is->pictq.mutex);

            if (frame_queue_nb_remaining(&is->pictq) > 1) {
                Frame *nextvp = frame_queue_peek_next(&is->pictq);
                duration = vp_duration(is, vp, nextvp);
                if (!is->step && (framedrop>0 || (framedrop && get_master_sync_type(is) != AV_SYNC_VIDEO_MASTER)) && time > is->frame_timer + duration) {
                    is->frame_drops_late++;
                    frame_queue_next(&is->pictq);
                    goto retry;
                }
            }

            if (is->subtitle_st) {
                while (frame_queue_nb_remaining(&is->subpq) > 0) {
                    sp = frame_queue_peek(&is->subpq);

                    if (frame_queue_nb_remaining(&is->subpq) > 1)
                        sp2 = frame_queue_peek_next(&is->subpq);
                    else
                        sp2 = NULL;

                    const double vid_pts = get_clock_pts(&is->vidclk);
                    if (sp->serial != is->subtitleq.serial.load()
                        || (vid_pts > (sp->pts + ((float)sp->sub.end_display_time / 1000)))
                        || (sp2 && vid_pts > (sp2->pts + ((float)sp2->sub.start_display_time / 1000))))
                    {
                        if (sp->uploaded) {
                            for (unsigned int i = 0; i < sp->sub.num_rects; i++) {
                                ClearSubtitleRect(is->sub_rgba, is->sub_width, is->sub_height, sp->sub.rects[i]);
                            }
                        }
                        frame_queue_next(&is->subpq);
                    }
                    else {
                        break;
                    }
                }
            }

            frame_queue_next(&is->pictq);
            is->force_refresh = 1;

            if (is->step && !is->paused)
                stream_toggle_pause(is);
        }
    display:
        /* display picture */
        if (is->force_refresh && is->pictq.rindex_shown)
            video_display(is);
    }
    is->force_refresh = 0;

    //启动或跳转时主时钟可能尚未有效，不能直接转成整数。
    double elapsed = get_master_clock(is);
    if (is->ic->start_time != AV_NOPTS_VALUE)
        elapsed -= is->ic->start_time / static_cast<double>(AV_TIME_BASE);
    if (std::isfinite(elapsed) && elapsed >= 0.0 && elapsed <= INT_MAX) {
        int seconds = static_cast<int>(elapsed);
        if (seconds != is->last_reported_seconds) {
            is->last_reported_seconds = seconds;
            emit SigVideoPlaySeconds(seconds);
        }
    }
}

/* display the current picture, if any */
void VideoCtl::video_display(VideoState *is)
{
    video_image_display(is);
}

//将当前解码帧打包为与 AVFrame 解耦的快照，交给 Qt QOpenGLWidget 在主线程渲染
void VideoCtl::video_image_display(VideoState *is)
{
    Frame *vp = frame_queue_peek_last(&is->pictq);
    if (!vp || !vp->frame || vp->frame->width <= 0 || vp->frame->height <= 0) {
        return;
    }

    Frame *sp = NULL;
    if (is->subtitle_st && frame_queue_nb_remaining(&is->subpq) > 0) {
        sp = frame_queue_peek(&is->subpq);
        if (vp->pts >= sp->pts + ((float)sp->sub.start_display_time / 1000)) {
            if (!sp->uploaded) {
                if (!sp->width || !sp->height) {
                    sp->width = vp->width;
                    sp->height = vp->height;
                }
                if (is->sub_width != sp->width || is->sub_height != sp->height ||
                    is->sub_rgba.size() != static_cast<size_t>(sp->width) * static_cast<size_t>(sp->height) * 4) {
                    is->sub_width = sp->width;
                    is->sub_height = sp->height;
                    is->sub_rgba.assign(static_cast<size_t>(sp->width) * static_cast<size_t>(sp->height) * 4, 0);
                }

                for (unsigned int i = 0; i < sp->sub.num_rects; i++) {
                    AVSubtitleRect *sub_rect = sp->sub.rects[i];
                    sub_rect->x = av_clip(sub_rect->x, 0, sp->width);
                    sub_rect->y = av_clip(sub_rect->y, 0, sp->height);
                    sub_rect->w = av_clip(sub_rect->w, 0, sp->width - sub_rect->x);
                    sub_rect->h = av_clip(sub_rect->h, 0, sp->height - sub_rect->y);
                    if (sub_rect->w <= 0 || sub_rect->h <= 0) {
                        continue;
                    }

                    is->sub_convert_ctx = sws_getCachedContext(is->sub_convert_ctx,
                        sub_rect->w, sub_rect->h, AV_PIX_FMT_PAL8,
                        sub_rect->w, sub_rect->h, AV_PIX_FMT_RGBA,
                        0, NULL, NULL, NULL);
                    if (!is->sub_convert_ctx) {
                        av_log(NULL, AV_LOG_FATAL, "Cannot initialize the subtitle conversion context\n");
                        break;
                    }
                    uint8_t *dstData[4] = {
                        is->sub_rgba.data() + (static_cast<size_t>(sub_rect->y) * static_cast<size_t>(sp->width) + static_cast<size_t>(sub_rect->x)) * 4,
                        nullptr, nullptr, nullptr
                    };
                    int dstLinesize[4] = { sp->width * 4, 0, 0, 0 };
                    sws_scale(is->sub_convert_ctx, (const uint8_t * const *)sub_rect->data, sub_rect->linesize,
                        0, sub_rect->h, dstData, dstLinesize);
                }
                sp->uploaded = 1;
            }
        }
        else {
            sp = NULL;
        }
    }

    auto out = std::make_shared<VideoFrameData>();
    AVFrame *f = vp->frame;
    out->width = f->width;
    out->height = f->height;
    out->sarNum = vp->sar.num;
    out->sarDen = vp->sar.den > 0 ? vp->sar.den : 1;
    out->flipV = false;
    out->fullRange = (f->format == AV_PIX_FMT_YUVJ420P || f->color_range == AVCOL_RANGE_JPEG);
    out->bt709 = (f->colorspace == AVCOL_SPC_BT709 ||
                  (f->colorspace == AVCOL_SPC_UNSPECIFIED && f->height >= 720));

    if (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P) {
        const int uvW = (f->width + 1) / 2;
        const int uvH = (f->height + 1) / 2;
        out->format = VideoFrameData::PixelFormat::YUV420P;
        CopyPlane(f->data[0], f->linesize[0], f->width, f->height, out->plane0);
        CopyPlane(f->data[1], f->linesize[1], uvW, uvH, out->plane1);
        CopyPlane(f->data[2], f->linesize[2], uvW, uvH, out->plane2);
    }
    else if (f->format == AV_PIX_FMT_NV12) {
        const int uvW = (f->width + 1) / 2;
        const int uvH = (f->height + 1) / 2;
        out->format = VideoFrameData::PixelFormat::NV12;
        CopyPlane(f->data[0], f->linesize[0], f->width, f->height, out->plane0);
        CopyPlane(f->data[1], f->linesize[1], uvW * 2, uvH, out->plane1);
    }
    else {
        out->format = VideoFrameData::PixelFormat::RGBA;
        is->img_convert_ctx = sws_getCachedContext(is->img_convert_ctx,
            f->width, f->height, static_cast<AVPixelFormat>(f->format),
            f->width, f->height, AV_PIX_FMT_RGBA,
            SWS_BICUBIC, NULL, NULL, NULL);
        if (!is->img_convert_ctx) {
            av_log(NULL, AV_LOG_FATAL, "Cannot initialize the conversion context\n");
            return;
        }
        out->plane0.resize(static_cast<size_t>(f->width) * static_cast<size_t>(f->height) * 4);
        uint8_t *dstData[4] = { out->plane0.data(), nullptr, nullptr, nullptr };
        int dstLinesize[4] = { f->width * 4, 0, 0, 0 };
        sws_scale(is->img_convert_ctx, (const uint8_t * const *)f->data, f->linesize,
            0, f->height, dstData, dstLinesize);
    }

    if (sp && !is->sub_rgba.empty() && is->sub_width > 0 && is->sub_height > 0) {
        out->subWidth = is->sub_width;
        out->subHeight = is->sub_height;
        out->subRgba = is->sub_rgba;
    }

    if (m_nFrameW != f->width || m_nFrameH != f->height) {
        m_nFrameW = f->width;
        m_nFrameH = f->height;
        emit SigFrameDimensionsChanged(m_nFrameW, m_nFrameH);
    }

    FrameCallback cb;
    {
        std::lock_guard<std::mutex> lock(m_frameCallbackMutex);
        cb = m_frameCallback;
    }
    if (cb) {
        cb(std::move(out));
    }
}
