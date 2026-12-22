#pragma once

#include "playback/videoframe.h"

#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>

#include <atomic>
#include <memory>
#include <mutex>

// 基于 QOpenGLWidget 的硬件加速视频渲染控件，在主线程完成纹理上传与绘制。
class VideoGLWidget : public QOpenGLWidget, protected QOpenGLFunctions
{
    Q_OBJECT

public:
    explicit VideoGLWidget(QWidget *parent = nullptr);
    ~VideoGLWidget() override;

    // 线程安全：解码/刷新线程提交新帧，自动合并并调度主线程重绘。
    void PresentFrame(VideoFramePtr frame);

    // 停止播放时清空画面。
    void Clear();

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

private:
    void OnFrameAvailable();
    void CleanupGL();
    void UploadTextures(const VideoFrameData &frame);
    void DrawVideoQuad(const VideoFrameData &frame);
    void DrawSubtitleQuad(const VideoFrameData &frame);
    void CalculateViewport(const VideoFrameData &frame, int fbW, int fbH,
                           int &outX, int &outY, int &outW, int &outH) const;

    std::mutex m_frameMutex;
    VideoFramePtr m_pendingFrame;
    VideoFramePtr m_currentFrame;
    std::atomic<bool> m_updateScheduled{false};
    bool m_frameDirty = false;
    bool m_glInitialized = false;

    std::unique_ptr<QOpenGLShaderProgram> m_videoProgram;
    std::unique_ptr<QOpenGLShaderProgram> m_subProgram;

    GLuint m_texY = 0;
    GLuint m_texU = 0;
    GLuint m_texV = 0;
    GLuint m_texSub = 0;

    int m_texWidth = 0;
    int m_texHeight = 0;
    VideoFrameData::PixelFormat m_texFormat = VideoFrameData::PixelFormat::YUV420P;
    int m_subTexWidth = 0;
    int m_subTexHeight = 0;
};
