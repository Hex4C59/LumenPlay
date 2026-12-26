#include "tst_regression.h"

#include "playback/videoctl.h"
#include "ui/playlist/playlist.h"
#include "ui/widgets/ctrlbar.h"
#include "ui/widgets/customslider.h"

#include <QApplication>
#include <QDir>
#include <QPushButton>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTimeEdit>
#include <QUuid>
#include <QtTest/QSignalSpy>
#include <QtTest/QtTest>

#include <atomic>
#include <memory>

void LocalPlaybackRegression::playlistRequests()
{
    Playlist playlist;
    QVERIFY(playlist.Init());
    auto *list = playlist.findChild<QListWidget *>("List");
    QVERIFY(list);
    QSignalSpy play(&playlist, &Playlist::SigPlay);
    QVERIFY(play.isValid());
    QCOMPARE(list->count(), 0);
    playlist.OnForwardPlay();
    playlist.OnBackwardPlay();
    playlist.OnAddFileAndPlay("clip.mp4.txt");
    QCOMPARE(play.count(), 0);
    QCOMPARE(list->count(), 0);

    QVERIFY(Playlist::IsSupportedMedia("clip.Mp4"));
    QVERIFY(Playlist::IsSupportedMedia("tone.WAV"));
    const QString path = QDir::current().filePath("clip.mp4");
    playlist.OnAddFile(path);
    playlist.OnAddFile(path);
    QCOMPARE(list->count(), 1);
    QCOMPARE(play.count(), 0);
    playlist.OnAddFileAndPlay(path);
    QCOMPARE(list->count(), 1);
    QCOMPARE(play.count(), 1);
    QCOMPARE(play.first().first().toString(), path);
}

void LocalPlaybackRegression::seekPreviewAndStop()
{
    CtrlBar bar;
    QVERIFY(bar.Init());
    bar.resize(900, 60);
    bar.show();
    auto *slider = bar.findChild<CustomSlider *>("PlaySlider");
    auto *elapsed = bar.findChild<QTimeEdit *>("VideoPlayTimeTimeEdit");
    auto *total = bar.findChild<QTimeEdit *>("VideoTotalTimeTimeEdit");
    QVERIFY(slider && elapsed && total);
    QSignalSpy seek(&bar, &CtrlBar::SigPlaySeek);
    QVERIFY(seek.isValid());
    bar.OnVideoTotalSeconds(0);
    QVERIFY(!slider->isEnabled());
    bar.OnVideoTotalSeconds(120);
    QVERIFY(slider->isEnabled());
    QCOMPARE(total->time(), QTime(0, 2, 0));

    const int w = slider->width();
    const int y = slider->height() / 2;
    QVERIFY(w > 240);
    QTest::mousePress(slider, Qt::LeftButton, Qt::NoModifier, QPoint(w / 4, y));
    QTest::mouseMove(slider, QPoint(w / 2, y));
    QCOMPARE(elapsed->time(), QTime(0, 1, 0));
    const int preview = slider->value();
    bar.OnVideoPlaySeconds(8);
    QCOMPARE(slider->value(), preview);
    QCOMPARE(elapsed->time(), QTime(0, 1, 0));
    QCOMPARE(seek.count(), 0);

    // 松开点不同于最后一次移动，防止使用过期的预览位置。
    const QPoint end(3 * w / 4, y);
    QTest::mouseRelease(slider, Qt::LeftButton, Qt::NoModifier, end);
    QCOMPARE(seek.count(), 1);
    const double position = seek.first().first().toDouble();
    QVERIFY(qAbs(position - double(end.x()) / w) <= 1.0 / slider->maximum());
    bar.OnStopFinished();
    QCOMPARE(slider->value(), 0);
    QVERIFY(!slider->isEnabled());
    QCOMPARE(elapsed->time(), QTime(0, 0, 0));
    QCOMPARE(total->time(), QTime(0, 0, 0));
    QCOMPARE(seek.count(), 1);
}

void LocalPlaybackRegression::muteRestore()
{
    CtrlBar bar;
    QVERIFY(bar.Init());
    auto *mute = bar.findChild<QPushButton *>("VolumeBtn");
    QVERIFY(mute);
    bar.OnVideopVolume(0.625);
    QSignalSpy volume(&bar, &CtrlBar::SigPlayVolume);
    QVERIFY(volume.isValid());
    QTest::mouseClick(mute, Qt::LeftButton);
    QCOMPARE(volume.count(), 1);
    QCOMPARE(volume.first().first().toDouble(), 0.0);
    QTest::mouseClick(mute, Qt::LeftButton);
    QCOMPARE(volume.count(), 2);
    QCOMPARE(volume.last().first().toDouble(), 0.625);
}

void LocalPlaybackRegression::decodeStopErrorReplay()
{
    auto *ctl = VideoCtl::GetInstance();
    QVERIFY(ctl);
    const auto shutdown = qScopeGuard([] { VideoCtl::Shutdown(); });
    for (const QString &name : {QStringLiteral("clip.mp4"), QStringLiteral("invalid.mp4"), QStringLiteral("clip.mp4")}) {
        const QString path = QDir::current().filePath(name);
        QVERIFY2(QFileInfo(path).size() > 0, qPrintable(path));
        // 跨线程信号排队到测试线程。每次播放均创建新的接收者和帧记录。
        QStringList errors;
        int stops = 0;
        QObject receiver;
        connect(ctl, &VideoCtl::SigPlayMsg, &receiver, [&](QString msg) { errors << msg; }, Qt::QueuedConnection);
        connect(ctl, &VideoCtl::SigStopFinished, &receiver, [&] { ++stops; }, Qt::QueuedConnection);
        enum FrameState { NoFrame, ValidFrame, BadFrame };
        auto state = std::make_shared<std::atomic<FrameState>>(NoFrame);
        ctl->SetFrameCallback([state](VideoFramePtr frame) {
            const bool valid = frame && frame->width == 320 && frame->height == 180 && !frame->plane0.empty();
            state->store(valid ? ValidFrame : BadFrame);
        });
        const auto cleanup = qScopeGuard([&] {
            VideoCtl::ClearFrameCallback();
            if (!stops) {
                ctl->OnStop();
                if (!QTest::qWaitFor([&] { return stops > 0; }, 5000))
                    qWarning() << "失败收尾时未收到停止通知" << path;
            }
        });

        QVERIFY(ctl->StartPlay(path));
        if (name == "invalid.mp4") {
            QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() && stops > 0, 5000);
            QVERIFY(!errors.first().trimmed().isEmpty());
            QCOMPARE(state->load(), NoFrame);
        } else {
            QTRY_VERIFY_WITH_TIMEOUT(state->load() != NoFrame || stops || !errors.isEmpty(), 5000);
            QVERIFY2(errors.isEmpty(), qPrintable(errors.join(';')));
            QCOMPARE(stops, 0);
            QCOMPARE(state->load(), ValidFrame);
            ctl->OnStop();
            QTRY_COMPARE_WITH_TIMEOUT(stops, 1, 5000);
            QVERIFY2(errors.isEmpty(), qPrintable(errors.join(';')));
        }
        QCOMPARE(stops, 1);
    }
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("SDL_AUDIODRIVER", "dummy");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    const QString name = "LumenPlayTest-" + QUuid::createUuid().toString(QUuid::Id128);
    app.setApplicationName(name);
    const QString config = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (!config.contains(name) || QDir(config).exists()) {
        qCritical() << "无法隔离测试配置" << config;
        return 1;
    }
    LocalPlaybackRegression tests;
    const int result = QTest::qExec(&tests, argc, argv);
    // 只清理本进程创建的配置和空目录，绝不递归删除用户数据。
    QDir dir(config);
    if (dir.exists("player_config.ini"))
        dir.remove("player_config.ini");
    if (dir.exists() && !dir.rmdir(config)) {
        qCritical() << "无法清理测试配置" << config;
        return 1;
    }
    return result;
}
