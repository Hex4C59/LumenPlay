TEMPLATE = app
TARGET = tst_regression
QT += widgets testlib
CONFIG += console testcase c++17 no_include_pwd
UI_DIR = ui

# 只链接被测模块，不引入主窗口、OpenGL 控件或产品 main。
ROOT = $$clean_path($$PWD/..)
SRC = $$ROOT/src
INCLUDEPATH += $$SRC $$ROOT/lib $$ROOT/lib/ffmpeg/include
LIBS += -L$$ROOT/lib/SDL2 -lSDL2 \
        -L$$ROOT/lib/ffmpeg/lib -lavcodec -lavdevice -lavformat -lavutil -lswresample -lswscale \
        -L$$ROOT/lib/windows-kits/lib -lOle32

HEADERS += tst_regression.h \
           $$SRC/playback/videoctl.h \
           $$SRC/ui/playlist/playlist.h \
           $$SRC/ui/playlist/medialist.h \
           $$SRC/ui/widgets/ctrlbar.h \
           $$SRC/ui/widgets/customslider.h
SOURCES += tst_regression.cpp \
           $$SRC/common/globalhelper.cpp \
           $$SRC/playback/decoder.cpp \
           $$SRC/playback/queues.cpp \
           $$SRC/playback/videoctl.cpp \
           $$SRC/playback/videoctl_audio.cpp \
           $$SRC/playback/videoctl_clock.cpp \
           $$SRC/playback/videoctl_stream.cpp \
           $$SRC/playback/videoctl_video.cpp \
           $$SRC/ui/playlist/playlist.cpp \
           $$SRC/ui/playlist/medialist.cpp \
           $$SRC/ui/widgets/ctrlbar.cpp \
           $$SRC/ui/widgets/customslider.cpp
FORMS += $$SRC/ui/playlist/playlist.ui $$SRC/ui/widgets/ctrlbar.ui
RESOURCES += $$SRC/res/lumenplay.qrc
