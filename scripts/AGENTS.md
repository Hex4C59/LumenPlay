# AGENTS.md (`scripts/`)

管理本机开发、回归和打包入口。

| 名称 | 类型 | 作用说明 |
| :--- | :--- | :--- |
| `test.ps1` | 文件 | PowerShell 7 外置构建和本地播放回归，可加 `-BuildPlayer` 构建手验程序 |
| `build.cmd` | 文件 | 原有仓内 qmake、nmake 与 windeployqt 构建流程 |
| `gen-compile-commands.py` | 文件 | 生成 clangd 编译数据库 |
| `windows-publish.ps1` | 文件 | Windows 发布归档脚本，不属于回归流程 |

回归从仓库根用独立 `pwsh -NoProfile -File` 进程启动；临时环境只在该进程及其子进程生效。新产物写入 `E:\Cache`，不要将仓内旧 exe 作为验证对象。
