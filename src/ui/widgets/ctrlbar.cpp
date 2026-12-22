/*
 * @file 	ctrlbar.cpp
 * @date 	2018/03/10 22:27
 *
 * @author 	itisyang
 * @Contact	itisyang@gmail.com
 *
 * @brief 	控制界面
 * @note
 */
#include <QDebug>
#include <QTime>
 
#include "ctrlbar.h"
#include "ui_ctrlbar.h"

#include "common/globalhelper.h"

static QTime PlaybackTime(int nSeconds)
{
    //QTimeEdit 只能显示一天内的时间，滑块仍按媒体的实际时长计算。
    nSeconds = qBound(0, nSeconds, 24 * 60 * 60 - 1);
    return QTime(0, 0).addSecs(nSeconds);
}

CtrlBar::CtrlBar(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::CtrlBar),
    m_nTotalPlaySeconds(0),
    m_dLastVolumePercent(0.3),
    m_dPendingVolumePercent(0.3),
    m_bMuted(false)
{
    ui->setupUi(this);
    ui->PlaySlider->setEnabled(false);
    m_volumeSaveTimer.setSingleShot(true);
    m_volumeSaveTimer.setInterval(300);
}

CtrlBar::~CtrlBar()
{
    if (m_volumeSaveTimer.isActive())
    {
        m_volumeSaveTimer.stop();
        SavePendingVolume();
    }
    delete ui;
}

bool CtrlBar::Init()
{
    setStyleSheet(GlobalHelper::GetQssStr("://res/qss/ctrlbar.css"));

    GlobalHelper::SetIcon(ui->PlayOrPauseBtn, 12, QChar(0xf04b));
    GlobalHelper::SetIcon(ui->StopBtn, 12, QChar(0xf04d));
    GlobalHelper::SetIcon(ui->VolumeBtn, 12, QChar(0xf028));
    GlobalHelper::SetIcon(ui->PlaylistCtrlBtn, 12, QChar(0xf036));
    GlobalHelper::SetIcon(ui->ForwardBtn, 12, QChar(0xf051));
    GlobalHelper::SetIcon(ui->BackwardBtn, 12, QChar(0xf048));
    GlobalHelper::SetIcon(ui->SettingBtn, 12, QChar(0xf013));

    ui->PlaylistCtrlBtn->setToolTip("播放列表");
    ui->SettingBtn->setToolTip("设置");
    ui->VolumeBtn->setToolTip("静音");
    ui->ForwardBtn->setToolTip("下一个");
    ui->BackwardBtn->setToolTip("上一个");
    ui->StopBtn->setToolTip("停止");
    ui->PlayOrPauseBtn->setToolTip("播放");
    
    ConnectSignalSlots();

    double dPercent = -1.0;
    GlobalHelper::GetPlayVolume(dPercent);
    if (dPercent != -1.0)
    {
        emit SigPlayVolume(dPercent);
        OnVideopVolume(dPercent);
    }

    return true;

}

bool CtrlBar::ConnectSignalSlots()
{
    QList<bool> listRet;
    bool bRet;


    connect(ui->PlaylistCtrlBtn, &QPushButton::clicked, this, &CtrlBar::SigShowOrHidePlaylist);
    connect(ui->PlaySlider, &CustomSlider::SigCustomSliderValueChanged, this, &CtrlBar::OnPlaySliderValueChanged);
    connect(ui->PlaySlider, &CustomSlider::SigCustomSliderReleased, this, &CtrlBar::OnPlaySliderReleased);
    connect(ui->VolumeSlider, &CustomSlider::SigCustomSliderValueChanged, this, &CtrlBar::OnVolumeSliderValueChanged);
    connect(ui->BackwardBtn, &QPushButton::clicked, this, &CtrlBar::SigBackwardPlay);
    connect(ui->ForwardBtn, &QPushButton::clicked, this, &CtrlBar::SigForwardPlay);
    connect(&m_volumeSaveTimer, &QTimer::timeout, this, &CtrlBar::SavePendingVolume);

    return true;
}

void CtrlBar::OnVideoTotalSeconds(int nSeconds)
{
    m_nTotalPlaySeconds = qMax(0, nSeconds);
    ui->VideoTotalTimeTimeEdit->setTime(PlaybackTime(m_nTotalPlaySeconds));
    ui->PlaySlider->setEnabled(m_nTotalPlaySeconds > 0);
}

void CtrlBar::OnVideoPlaySeconds(int nSeconds)
{
    //用户正在拖拽进度条时，避免后台播放进度把滑块拉回旧位置
    if (ui->PlaySlider->isPressed())
    {
        return;
    }
    nSeconds = qMax(0, nSeconds);
    if (m_nTotalPlaySeconds > 0)
    {
        nSeconds = qMin(nSeconds, m_nTotalPlaySeconds);
        ui->PlaySlider->setValue(nSeconds * 1.0 / m_nTotalPlaySeconds * CustomSlider::MaxValue);
    }
    ui->VideoPlayTimeTimeEdit->setTime(PlaybackTime(nSeconds));
}

void CtrlBar::OnVideopVolume(double dPercent)
{
    dPercent = qBound(0.0, dPercent, 1.0);
    ui->VolumeSlider->setValue(qRound(dPercent * CustomSlider::MaxValue));

    if (dPercent <= 0.0)
    {
        m_bMuted = true;
        GlobalHelper::SetIcon(ui->VolumeBtn, 12, QChar(0xf026));
        ui->VolumeBtn->setToolTip("取消静音");
    }
    else
    {
        m_bMuted = false;
        m_dLastVolumePercent = dPercent;
        GlobalHelper::SetIcon(ui->VolumeBtn, 12, QChar(0xf028));
        ui->VolumeBtn->setToolTip("静音");
    }

    m_dPendingVolumePercent = dPercent;
    m_volumeSaveTimer.start();
}

void CtrlBar::OnPauseStat(bool bPaused)
{
    qDebug() << "CtrlBar::OnPauseStat" << bPaused;
    if (bPaused)
    {
        GlobalHelper::SetIcon(ui->PlayOrPauseBtn, 12, QChar(0xf04b));
        ui->PlayOrPauseBtn->setToolTip("播放");
    }
    else
    {
        GlobalHelper::SetIcon(ui->PlayOrPauseBtn, 12, QChar(0xf04c));
        ui->PlayOrPauseBtn->setToolTip("暂停");
    }
}

void CtrlBar::OnStopFinished()
{
    ui->PlaySlider->setValue(0);
    OnVideoTotalSeconds(0);
    OnVideoPlaySeconds(0);
    GlobalHelper::SetIcon(ui->PlayOrPauseBtn, 12, QChar(0xf04b));
    ui->PlayOrPauseBtn->setToolTip("播放");
}

void CtrlBar::OnPlaySliderValueChanged()
{
    if (m_nTotalPlaySeconds <= 0 || ui->PlaySlider->maximum() <= 0)
    {
        return;
    }
    //拖动过程中只实时预览时间，松开后再真正触发 Seek
    const double dPercent = ui->PlaySlider->value() * 1.0 / ui->PlaySlider->maximum();
    const int previewSeconds = qRound(dPercent * m_nTotalPlaySeconds);
    ui->VideoPlayTimeTimeEdit->setTime(PlaybackTime(previewSeconds));
}

void CtrlBar::OnPlaySliderReleased()
{
    if (ui->PlaySlider->maximum() <= 0)
    {
        return;
    }
    const double dPercent = ui->PlaySlider->value() * 1.0 / ui->PlaySlider->maximum();
    emit SigPlaySeek(dPercent);
    qDebug() << dPercent;
}

void CtrlBar::OnVolumeSliderValueChanged()
{
    double dPercent = ui->VolumeSlider->value()*1.0 / ui->VolumeSlider->maximum();
    emit SigPlayVolume(dPercent);

    OnVideopVolume(dPercent);
}

void CtrlBar::SavePendingVolume()
{
    double dPercent = m_dPendingVolumePercent;
    GlobalHelper::SavePlayVolume(dPercent);
}

void CtrlBar::on_PlayOrPauseBtn_clicked()
{
    emit SigPlayOrPause();
}

void CtrlBar::on_VolumeBtn_clicked()
{
    if (!m_bMuted)
    {
        emit SigPlayVolume(0.0);
        OnVideopVolume(0.0);
    }
    else
    {
        const double dRestoreVolume = (m_dLastVolumePercent > 0.0) ? m_dLastVolumePercent : 0.3;
        emit SigPlayVolume(dRestoreVolume);
        OnVideopVolume(dRestoreVolume);
    }
}

void CtrlBar::on_StopBtn_clicked()
{
    emit SigStop();
}

void CtrlBar::on_SettingBtn_clicked()
{
    //emit SigShowSetting();
}
