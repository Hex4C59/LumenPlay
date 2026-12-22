#include "videoglwidget.h"

#include <QMetaObject>
#include <QOpenGLContext>

#include <algorithm>
#include <cmath>

#ifndef GL_RED
#define GL_RED 0x1903
#endif
#ifndef GL_RG
#define GL_RG 0x8227
#endif

namespace {

const char *kVertexShader = R"(
attribute vec2 aPos;
attribute vec2 aTexCoord;
varying vec2 vTexCoord;
uniform int uFlipV;
void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
    vTexCoord = vec2(aTexCoord.x, uFlipV != 0 ? (1.0 - aTexCoord.y) : aTexCoord.y);
}
)";

// 支持 YUV420P (mode=0)、NV12 (mode=1) 和 RGBA (mode=2)，兼容 BT.601 / BT.709 及 Limited / Full Range
const char *kVideoFragmentShader = R"(
varying vec2 vTexCoord;
uniform sampler2D uTex0;
uniform sampler2D uTex1;
uniform sampler2D uTex2;
uniform int uFormat;
uniform int uFullRange;
uniform int uBt709;

void main() {
    if (uFormat == 2) {
        gl_FragColor = texture2D(uTex0, vTexCoord);
        return;
    }

    float y = texture2D(uTex0, vTexCoord).r;
    float u = 0.5;
    float v = 0.5;
    if (uFormat == 0) {
        u = texture2D(uTex1, vTexCoord).r;
        v = texture2D(uTex2, vTexCoord).r;
    } else {
        vec2 uv = texture2D(uTex1, vTexCoord).rg;
        u = uv.x;
        v = uv.y;
    }

    if (uFullRange == 0) {
        y = (y - 0.0627451) * 1.16438356;
        u = u - 0.5;
        v = v - 0.5;
    } else {
        u = u - 0.5;
        v = v - 0.5;
    }

    vec3 rgb;
    if (uBt709 != 0) {
        if (uFullRange == 0) {
            rgb.r = y + 1.792741 * v;
            rgb.g = y - 0.213249 * u - 0.532909 * v;
            rgb.b = y + 2.112402 * u;
        } else {
            rgb.r = y + 1.5748 * v;
            rgb.g = y - 0.187324 * u - 0.468124 * v;
            rgb.b = y + 1.8556 * u;
        }
    } else {
        if (uFullRange == 0) {
            rgb.r = y + 1.596027 * v;
            rgb.g = y - 0.391762 * u - 0.812968 * v;
            rgb.b = y + 2.017232 * u;
        } else {
            rgb.r = y + 1.402 * v;
            rgb.g = y - 0.344136 * u - 0.714136 * v;
            rgb.b = y + 1.772 * u;
        }
    }

    gl_FragColor = vec4(clamp(rgb, 0.0, 1.0), 1.0);
}
)";

const char *kSubFragmentShader = R"(
varying vec2 vTexCoord;
uniform sampler2D uSubTex;
void main() {
    gl_FragColor = texture2D(uSubTex, vTexCoord);
}
)";

void ConfigureTextureParams(QOpenGLFunctions *gl)
{
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

} // namespace

VideoGLWidget::VideoGLWidget(QWidget *parent)
    : QOpenGLWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

VideoGLWidget::~VideoGLWidget()
{
    if (context()) {
        makeCurrent();
        CleanupGL();
        doneCurrent();
    }
}

void VideoGLWidget::PresentFrame(VideoFramePtr frame)
{
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_pendingFrame = std::move(frame);
        m_frameDirty = true;
    }

    if (!m_updateScheduled.exchange(true)) {
        QMetaObject::invokeMethod(this, &VideoGLWidget::OnFrameAvailable, Qt::QueuedConnection);
    }
}

void VideoGLWidget::Clear()
{
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_pendingFrame.reset();
        m_currentFrame.reset();
        m_frameDirty = true;
    }
    update();
}

void VideoGLWidget::OnFrameAvailable()
{
    m_updateScheduled.store(false);
    update();
}

void VideoGLWidget::CleanupGL()
{
    if (!m_glInitialized) {
        return;
    }
    if (m_texY) {
        glDeleteTextures(1, &m_texY);
        m_texY = 0;
    }
    if (m_texU) {
        glDeleteTextures(1, &m_texU);
        m_texU = 0;
    }
    if (m_texV) {
        glDeleteTextures(1, &m_texV);
        m_texV = 0;
    }
    if (m_texSub) {
        glDeleteTextures(1, &m_texSub);
        m_texSub = 0;
    }
    m_videoProgram.reset();
    m_subProgram.reset();
    m_texWidth = 0;
    m_texHeight = 0;
    m_subTexWidth = 0;
    m_subTexHeight = 0;
    m_glInitialized = false;
}

void VideoGLWidget::initializeGL()
{
    initializeOpenGLFunctions();
    CleanupGL();

    if (context()) {
        connect(context(), &QOpenGLContext::aboutToBeDestroyed, this, [this]() {
            if (context()) {
                makeCurrent();
                CleanupGL();
                doneCurrent();
            }
        }, Qt::DirectConnection);
    }

    m_videoProgram = std::make_unique<QOpenGLShaderProgram>();
    m_videoProgram->addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexShader);
    m_videoProgram->addShaderFromSourceCode(QOpenGLShader::Fragment, kVideoFragmentShader);
    m_videoProgram->link();

    m_subProgram = std::make_unique<QOpenGLShaderProgram>();
    m_subProgram->addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexShader);
    m_subProgram->addShaderFromSourceCode(QOpenGLShader::Fragment, kSubFragmentShader);
    m_subProgram->link();

    glGenTextures(1, &m_texY);
    glGenTextures(1, &m_texU);
    glGenTextures(1, &m_texV);
    glGenTextures(1, &m_texSub);

    for (GLuint tex : {m_texY, m_texU, m_texV, m_texSub}) {
        glBindTexture(GL_TEXTURE_2D, tex);
        ConfigureTextureParams(this);
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    m_glInitialized = true;

    // 全屏切换重建上下文时，强制重新上传当前暂停帧。
    std::lock_guard<std::mutex> lock(m_frameMutex);
    if (m_currentFrame) {
        m_frameDirty = true;
    }
}

void VideoGLWidget::resizeGL(int w, int h)
{
    Q_UNUSED(w);
    Q_UNUSED(h);
}

void VideoGLWidget::UploadTextures(const VideoFrameData &frame)
{
    const bool needRealloc = (frame.width != m_texWidth ||
                              frame.height != m_texHeight ||
                              frame.format != m_texFormat);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    if (frame.format == VideoFrameData::PixelFormat::YUV420P) {
        const int uvW = (frame.width + 1) / 2;
        const int uvH = (frame.height + 1) / 2;

        glBindTexture(GL_TEXTURE_2D, m_texY);
        if (needRealloc) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, frame.width, frame.height, 0,
                         GL_RED, GL_UNSIGNED_BYTE, frame.plane0.data());
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height,
                            GL_RED, GL_UNSIGNED_BYTE, frame.plane0.data());
        }

        glBindTexture(GL_TEXTURE_2D, m_texU);
        if (needRealloc) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, uvW, uvH, 0,
                         GL_RED, GL_UNSIGNED_BYTE, frame.plane1.data());
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvW, uvH,
                            GL_RED, GL_UNSIGNED_BYTE, frame.plane1.data());
        }

        glBindTexture(GL_TEXTURE_2D, m_texV);
        if (needRealloc) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, uvW, uvH, 0,
                         GL_RED, GL_UNSIGNED_BYTE, frame.plane2.data());
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvW, uvH,
                            GL_RED, GL_UNSIGNED_BYTE, frame.plane2.data());
        }
    } else if (frame.format == VideoFrameData::PixelFormat::NV12) {
        const int uvW = (frame.width + 1) / 2;
        const int uvH = (frame.height + 1) / 2;

        glBindTexture(GL_TEXTURE_2D, m_texY);
        if (needRealloc) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, frame.width, frame.height, 0,
                         GL_RED, GL_UNSIGNED_BYTE, frame.plane0.data());
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height,
                            GL_RED, GL_UNSIGNED_BYTE, frame.plane0.data());
        }

        glBindTexture(GL_TEXTURE_2D, m_texU);
        if (needRealloc) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RG, uvW, uvH, 0,
                         GL_RG, GL_UNSIGNED_BYTE, frame.plane1.data());
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, uvW, uvH,
                            GL_RG, GL_UNSIGNED_BYTE, frame.plane1.data());
        }
    } else {
        glBindTexture(GL_TEXTURE_2D, m_texY);
        if (needRealloc) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, frame.width, frame.height, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, frame.plane0.data());
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height,
                            GL_RGBA, GL_UNSIGNED_BYTE, frame.plane0.data());
        }
    }

    m_texWidth = frame.width;
    m_texHeight = frame.height;
    m_texFormat = frame.format;

    if (!frame.subRgba.empty() && frame.subWidth > 0 && frame.subHeight > 0) {
        glBindTexture(GL_TEXTURE_2D, m_texSub);
        if (frame.subWidth != m_subTexWidth || frame.subHeight != m_subTexHeight) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, frame.subWidth, frame.subHeight, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, frame.subRgba.data());
            m_subTexWidth = frame.subWidth;
            m_subTexHeight = frame.subHeight;
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.subWidth, frame.subHeight,
                            GL_RGBA, GL_UNSIGNED_BYTE, frame.subRgba.data());
        }
    }

    glBindTexture(GL_TEXTURE_2D, 0);
}

void VideoGLWidget::CalculateViewport(const VideoFrameData &frame, int fbW, int fbH,
                                      int &outX, int &outY, int &outW, int &outH) const
{
    if (frame.width <= 0 || frame.height <= 0 || fbW <= 0 || fbH <= 0) {
        outX = outY = 0;
        outW = std::max(fbW, 1);
        outH = std::max(fbH, 1);
        return;
    }

    double sar = 1.0;
    if (frame.sarNum > 0 && frame.sarDen > 0) {
        sar = static_cast<double>(frame.sarNum) / static_cast<double>(frame.sarDen);
    }
    const double aspectRatio = sar * static_cast<double>(frame.width) / static_cast<double>(frame.height);

    int h = fbH;
    int w = static_cast<int>(std::lround(h * aspectRatio));
    if (w > fbW) {
        w = fbW;
        h = static_cast<int>(std::lround(w / aspectRatio));
    }
    outW = std::max(w, 1);
    outH = std::max(h, 1);
    outX = (fbW - outW) / 2;
    outY = (fbH - outH) / 2;
}

void VideoGLWidget::DrawVideoQuad(const VideoFrameData &frame)
{
    static const GLfloat kVertices[] = {
        -1.0f, -1.0f,
         1.0f, -1.0f,
        -1.0f,  1.0f,
         1.0f,  1.0f,
    };
    static const GLfloat kTexCoords[] = {
        0.0f, 1.0f,
        1.0f, 1.0f,
        0.0f, 0.0f,
        1.0f, 0.0f,
    };

    m_videoProgram->bind();

    const int posLoc = m_videoProgram->attributeLocation("aPos");
    const int texLoc = m_videoProgram->attributeLocation("aTexCoord");
    m_videoProgram->enableAttributeArray(posLoc);
    m_videoProgram->enableAttributeArray(texLoc);
    m_videoProgram->setAttributeArray(posLoc, GL_FLOAT, kVertices, 2);
    m_videoProgram->setAttributeArray(texLoc, GL_FLOAT, kTexCoords, 2);

    int fmtCode = 0;
    if (frame.format == VideoFrameData::PixelFormat::NV12) {
        fmtCode = 1;
    } else if (frame.format == VideoFrameData::PixelFormat::RGBA) {
        fmtCode = 2;
    }

    m_videoProgram->setUniformValue("uFlipV", frame.flipV ? 1 : 0);
    m_videoProgram->setUniformValue("uFormat", fmtCode);
    m_videoProgram->setUniformValue("uFullRange", frame.fullRange ? 1 : 0);
    m_videoProgram->setUniformValue("uBt709", frame.bt709 ? 1 : 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_texY);
    m_videoProgram->setUniformValue("uTex0", 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_texU);
    m_videoProgram->setUniformValue("uTex1", 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_texV);
    m_videoProgram->setUniformValue("uTex2", 2);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    m_videoProgram->disableAttributeArray(posLoc);
    m_videoProgram->disableAttributeArray(texLoc);
    m_videoProgram->release();
}

void VideoGLWidget::DrawSubtitleQuad(const VideoFrameData &frame)
{
    if (frame.subRgba.empty() || frame.subWidth <= 0 || frame.subHeight <= 0) {
        return;
    }

    static const GLfloat kVertices[] = {
        -1.0f, -1.0f,
         1.0f, -1.0f,
        -1.0f,  1.0f,
         1.0f,  1.0f,
    };
    static const GLfloat kTexCoords[] = {
        0.0f, 1.0f,
        1.0f, 1.0f,
        0.0f, 0.0f,
        1.0f, 0.0f,
    };

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    m_subProgram->bind();
    const int posLoc = m_subProgram->attributeLocation("aPos");
    const int texLoc = m_subProgram->attributeLocation("aTexCoord");
    m_subProgram->enableAttributeArray(posLoc);
    m_subProgram->enableAttributeArray(texLoc);
    m_subProgram->setAttributeArray(posLoc, GL_FLOAT, kVertices, 2);
    m_subProgram->setAttributeArray(texLoc, GL_FLOAT, kTexCoords, 2);
    m_subProgram->setUniformValue("uFlipV", 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_texSub);
    m_subProgram->setUniformValue("uSubTex", 0);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    m_subProgram->disableAttributeArray(posLoc);
    m_subProgram->disableAttributeArray(texLoc);
    m_subProgram->release();

    glDisable(GL_BLEND);
}

void VideoGLWidget::paintGL()
{
    const qreal dpr = devicePixelRatioF();
    const int fbW = std::max(1, static_cast<int>(std::lround(width() * dpr)));
    const int fbH = std::max(1, static_cast<int>(std::lround(height() * dpr)));

    glViewport(0, 0, fbW, fbH);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    VideoFramePtr frame;
    bool needUpload = false;
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        if (m_pendingFrame) {
            m_currentFrame = std::move(m_pendingFrame);
        }
        frame = m_currentFrame;
        needUpload = m_frameDirty;
        m_frameDirty = false;
    }

    if (!frame || frame->width <= 0 || frame->height <= 0 || !m_videoProgram || !m_videoProgram->isLinked()) {
        return;
    }

    if (needUpload) {
        UploadTextures(*frame);
    }

    int vx = 0, vy = 0, vw = fbW, vh = fbH;
    CalculateViewport(*frame, fbW, fbH, vx, vy, vw, vh);
    glViewport(vx, vy, vw, vh);

    DrawVideoQuad(*frame);
    DrawSubtitleQuad(*frame);
}
