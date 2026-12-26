# LumenPlay


[![GitHub issues](https://img.shields.io/github/issues/itisyang/playerdemo.svg)](https://github.com/itisyang/playerdemo/issues)
[![GitHub stars](https://img.shields.io/github/stars/itisyang/playerdemo.svg)](https://github.com/itisyang/playerdemo/stargazers)
[![GitHub forks](https://img.shields.io/github/forks/itisyang/playerdemo.svg)](https://github.com/itisyang/playerdemo/network)
[![GitHub release](https://img.shields.io/github/release/itisyang/playerdemo.svg)](https://github.com/itisyang/playerdemo/releases)
![language](https://img.shields.io/badge/language-c++-DeepPink.svg)
[![GitHub license](https://img.shields.io/github/license/itisyang/playerdemo.svg)](https://github.com/itisyang/playerdemo/blob/master/LICENSE)

一个视频播放器，开源版 potplayer。  
用于学习和交流音视频技术。  
欢迎音视频开发爱好者交流相关问题。  
https://itisyang.github.io/playerdemo/

## 简介
- 使用 FFmpeg 5.1 解码，SDL2 2.26.2 输出音频，Qt `QOpenGLWidget` 显示视频。
- Windows 开发环境为 Qt 6.8.3 和 MSVC x64。
- 使用 qmake 管理工程，可在 Qt Creator 中打开 `lumenplay.pro`。

![playerdemo_play](https://cdn.staticaly.com/gh/itisyang/MyImages@master/images/playerdemo_play.png)

## 源码目录

程序从 `src/main.cpp` 启动。主窗口在 `src/ui/mainwid.cpp` 中连接各个控件和播放器的信号与槽。

| 目录 | 内容 |
| --- | --- |
| `src/ui/widgets/` | 标题栏、控制栏、视频显示区和滑块 |
| `src/ui/playlist/` | 播放列表和媒体列表控件 |
| `src/ui/dialogs/` | 关于窗口和设置窗口 |
| `src/playback/` | 播放控制、读流、解码、队列、音视频同步和渲染 |
| `src/common/` | 配置读写、样式和图标工具、线程辅助类 |
| `src/res/` | Qt 资源清单、样式表、菜单、字体、图标和 Windows 资源 |

播放控制从 `playback/videoctl.cpp` 进入。同一类的读流、音频、视频和时钟实现分别在
`videoctl_stream.cpp`、`videoctl_audio.cpp`、`videoctl_video.cpp` 和 `videoctl_clock.cpp`。
播放状态定义在 `state.h`，队列和解码器分别见 `queues.h` 和 `decoder.h`。

同一控件的 `.h`、`.cpp` 和 `.ui` 放在一起。跨目录引用头文件时从 `src/` 开始写相对路径，
例如 `#include "playback/videoctl.h"`。

## 沟通
- Issues: 欢迎给我提 issues，关于本项目的问题，请优先提 issues，我会尽量当天回复。

## Windows 构建和运行

首次构建需将与 `lib/` 中导入库匹配的 FFmpeg 和 SDL2 x64 DLL 放入 `bin/`。
如需自定义工具链，设置 `QT_ROOT` 指向 Qt 的 MSVC 安装目录，`VCVARS64` 指向 `vcvars64.bat`。

从项目根目录运行本地回归。需要 PowerShell 7、Qt Test 和 PATH 中可生成样本的 `ffmpeg.exe`。

```powershell
pwsh -NoProfile -File .\scripts\test.ps1
# 加上 -BuildPlayer 同时构建桌面程序，使用打印出的 exe 和样本路径手验
pwsh -NoProfile -File .\scripts\test.ps1 -BuildPlayer
```

新增构建、样本和报告放在 `E:\Cache`。自动化覆盖控件和实际解码，不代表已验证上屏和声音。环境、验收清单与 OpenSpec / TDD 流程见[开发与回归](DEVELOPMENT.md)。原 `scripts/build.cmd` 仍在仓内 `build/` 构建并部署到 `bin/`，回归不使用该目录的旧程序。

使用 Zed 或 clangd 时，首次构建后以及增删源文件后运行
`python scripts/gen-compile-commands.py`，更新根目录的 `compile_commands.json`。

## Linux平台编译调试  
1. 安装 SDL2相关的开发包 libsdl2-dev。  
    ```
    sudo apt-get install libsdl2-dev
    ```
2. 安装 FFmpeg相关的开发包 libavformat-dev、libavutil-dev、libavcodec-dev、libswscale-dev...
    ```
    sudo apt-get install libavformat-dev
    sudo apt-get install libavutil-dev
    sudo apt-get install libavcodec-dev
    sudo apt-get install libswscale-dev
    ```
3. 使用 QtCreator 打开 `lumenplay.pro`。
4. 编译运行。  

## Macos平台编译调试
1. 安装 FFmpeg相关的开发包。
    ```
    brew install ffmpeg
    ```
2. 使用 QtCreator 打开 `lumenplay.pro`。
3. 修改 lumenplay.pro 配置 ffmpeg、SDL2 头文件和库目录。
    ```
    # 将下面的路径改为自己设备上的路径
    macx {
        INCLUDEPATH += /usr/local/Cellar/sdl2/2.24.1/include
        LIBS += -L/usr/local/Cellar/sdl2/2.24.1/lib -lSDL2
        INCLUDEPATH += /usr/local/Cellar/ffmpeg@5.1.1/5.1.1_1/include
        LIBS += -L/usr/local/Cellar/ffmpeg@5.1.1/5.1.1_1/lib -lavcodec -lavdevice -lavfilter -lavformat -lavutil -lswresample -lswscale
    }
    ```
    *通过 brew info ffmpeg 查询 ffmpeg 安装目录*  
    *ffmpeg 安装时会自动安装SDL2依赖，通过 brew info SDL2 查询 SDL2 安装目录*  

4. 编译运行。  

## 其他

    编译时，注意统一静态库与动态库的版本、位数。若开发环境为64位，库及头文件均要64位。  

