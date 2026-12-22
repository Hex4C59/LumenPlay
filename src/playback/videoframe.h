#pragma once

#include <cstdint>
#include <memory>
#include <vector>

// 传递给 Qt OpenGL 渲染控件的视频帧快照（与 FFmpeg AVFrame 生命周期解耦）
struct VideoFrameData {
    enum class PixelFormat {
        YUV420P,
        NV12,
        RGBA,
    };

    PixelFormat format = PixelFormat::YUV420P;
    int width = 0;
    int height = 0;
    int sarNum = 0;
    int sarDen = 1;
    bool flipV = false;
    bool fullRange = false;
    bool bt709 = false;

    // 紧凑排列的像素平面数据：
    // YUV420P: plane0=Y (w*h), plane1=U ((w/2)*(h/2)), plane2=V ((w/2)*(h/2))
    // NV12:    plane0=Y (w*h), plane1=UV ((w/2)*(h/2)*2)
    // RGBA:    plane0=RGBA (w*h*4)
    std::vector<uint8_t> plane0;
    std::vector<uint8_t> plane1;
    std::vector<uint8_t> plane2;

    // 可选位图字幕叠加层（RGBA，尺寸为 subWidth x subHeight）
    int subWidth = 0;
    int subHeight = 0;
    std::vector<uint8_t> subRgba;
};

using VideoFramePtr = std::shared_ptr<const VideoFrameData>;
