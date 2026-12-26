#pragma once

#include <QObject>

class LocalPlaybackRegression : public QObject
{
    Q_OBJECT

private slots:
    void playlistRequests();
    void seekPreviewAndStop();
    void muteRestore();
    void decodeStopErrorReplay();
};
