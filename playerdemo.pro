TEMPLATE = app
TARGET = playerdemo
DESTDIR = $$PWD/bin
QT += core gui widgets opengl openglwidgets

# 在 build/ 中运行 qmake，生成的表单和编译中间文件随构建目录存放。
CONFIG += no_include_pwd
UI_DIR = ui
INCLUDEPATH += $$PWD/src

# 兼容直接在源码目录运行 qmake 的情况。
equals(OUT_PWD, $$PWD) {
    UI_DIR = build/ui
    MOC_DIR = build
    RCC_DIR = build
    OBJECTS_DIR = build
}

win32 {
LIBS += -L$$PWD/lib/SDL2 \
    -L$$PWD/lib/ffmpeg/lib \
    -lSDL2 \
    -lavcodec \
    -lavdevice \
    -lavfilter \
    -lavformat \
    -lavutil \
    -lswresample \
    -lswscale \
    -L$$PWD/lib/windows-kits/lib \
    -lOle32

INCLUDEPATH += $$PWD/lib \
    $$PWD/lib/ffmpeg/include
}


###cmd install lib
#sudo apt-get install ffmpeg
#sudo apt-get install libavformat-dev
#sudo apt-get install libavutil-dev
#sudo apt-get install libavcodec-dev
#sudo apt-get install libswscale-dev
#sudo apt-get install libsdl2-dev
###
unix {
LIBS += \
    -lSDL2 \
    -lavcodec \
    -lavdevice \
    -lavfilter \
    -lavformat \
    -lavutil \
    -lswresample \
    -lswscale
}

macx {
    INCLUDEPATH += /usr/local/Cellar/sdl2/2.24.1/include
    LIBS += -L/usr/local/Cellar/sdl2/2.24.1/lib -lSDL2
    INCLUDEPATH += /usr/local/Cellar/ffmpeg@5.1.1/5.1.1_1/include
    LIBS += -L/usr/local/Cellar/ffmpeg@5.1.1/5.1.1_1/lib -lavcodec -lavdevice -lavfilter -lavformat -lavutil -lswresample -lswscale
}

HEADERS += src/common/customthread.h \
    src/common/globalhelper.h \
    src/playback/decoder.h \
    src/playback/queues.h \
    src/playback/state.h \
    src/playback/videoctl.h \
    src/playback/videoframe.h \
    src/ui/dialogs/about.h \
    src/ui/dialogs/settingwid.h \
    src/ui/mainwid.h \
    src/ui/playlist/medialist.h \
    src/ui/playlist/playlist.h \
    src/ui/widgets/ctrlbar.h \
    src/ui/widgets/customslider.h \
    src/ui/widgets/show.h \
    src/ui/widgets/title.h \
    src/ui/widgets/videoglwidget.h

SOURCES += src/main.cpp \
    src/common/customthread.cpp \
    src/common/globalhelper.cpp \
    src/playback/decoder.cpp \
    src/playback/queues.cpp \
    src/playback/videoctl.cpp \
    src/playback/videoctl_audio.cpp \
    src/playback/videoctl_clock.cpp \
    src/playback/videoctl_stream.cpp \
    src/playback/videoctl_video.cpp \
    src/ui/dialogs/about.cpp \
    src/ui/dialogs/settingwid.cpp \
    src/ui/mainwid.cpp \
    src/ui/playlist/medialist.cpp \
    src/ui/playlist/playlist.cpp \
    src/ui/widgets/ctrlbar.cpp \
    src/ui/widgets/customslider.cpp \
    src/ui/widgets/show.cpp \
    src/ui/widgets/title.cpp \
    src/ui/widgets/videoglwidget.cpp

FORMS += src/ui/dialogs/about.ui \
    src/ui/dialogs/settingwid.ui \
    src/ui/mainwid.ui \
    src/ui/playlist/playlist.ui \
    src/ui/widgets/ctrlbar.ui \
    src/ui/widgets/show.ui \
    src/ui/widgets/title.ui

RESOURCES += src/res/playerdemo.qrc
