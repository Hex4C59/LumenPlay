#include <QFile>
#include <QDebug>
#include <QSettings>
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>

#include "globalhelper.h"

const QString PLAYER_CONFIG = "player_config.ini";

const QString APP_VERSION = "0.1.0";

static QString GetConfigFilePath(bool createDir)
{
    QString configDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (configDir.isEmpty())
    {
        configDir = QCoreApplication::applicationDirPath();
    }
    if (createDir)
    {
        QDir().mkpath(configDir);
    }
    return QDir(configDir).filePath(PLAYER_CONFIG);
}

GlobalHelper::GlobalHelper()
{

}

QString GlobalHelper::GetQssStr(QString strQssPath)
{
    QString strQss;
    QFile FileQss(strQssPath);
    if (FileQss.open(QIODevice::ReadOnly))
    {
        strQss = FileQss.readAll();
        FileQss.close();
    }
    else
    {
        qDebug() << "读取样式表失败" << strQssPath;
    }
    return strQss;
}

void GlobalHelper::SetIcon(QPushButton* btn, int iconSize, QChar icon)
{
    QFont font;
    font.setFamily("FontAwesome");
    font.setPointSize(iconSize);

    btn->setFont(font);
    btn->setText(icon);
}

void GlobalHelper::SavePlaylist(QStringList& playList)
{
    const QString strPlayerConfigFileName = GetConfigFilePath(true);
    QSettings settings(strPlayerConfigFileName, QSettings::IniFormat);
    settings.beginWriteArray("playlist");
    for (int i = 0; i < playList.size(); ++i)
    {
        settings.setArrayIndex(i);
        settings.setValue("movie", playList.at(i));
    }
    settings.endArray();
}

void GlobalHelper::GetPlaylist(QStringList& playList)
{
    const QString strPlayerConfigFileName = GetConfigFilePath(false);
    QSettings settings(strPlayerConfigFileName, QSettings::IniFormat);

    int size = settings.beginReadArray("playlist");
    for (int i = 0; i < size; ++i) 
    {
        settings.setArrayIndex(i);
        playList.append(settings.value("movie").toString());
    }
    settings.endArray();
}

void GlobalHelper::SavePlayVolume(double& nVolume)
{
    const QString strPlayerConfigFileName = GetConfigFilePath(true);
    QSettings settings(strPlayerConfigFileName, QSettings::IniFormat);
    settings.setValue("volume/size", nVolume);
}

void GlobalHelper::GetPlayVolume(double& nVolume)
{
    const QString strPlayerConfigFileName = GetConfigFilePath(false);
    QSettings settings(strPlayerConfigFileName, QSettings::IniFormat);
    nVolume = settings.value("volume/size", nVolume).toDouble();
}

QString GlobalHelper::GetAppVersion()
{
    return APP_VERSION;
}

