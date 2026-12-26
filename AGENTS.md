# AGENTS.md

本文件记录本仓库的协作约定，供人和 AI 助手共同遵守。

## 仓库性质

`LumenPlay` 的上游是 [itisyang/playerdemo](https://github.com/itisyang/playerdemo)。
当前仓库是个人 fork（`Hex4C59/LumenPlay`）。

## Git 提交规则

### 只推送到 fork，不向上游提 PR

**所有改动只提交并推送到 fork 仓库 `origin`（`Hex4C59/LumenPlay`）。**

- 不向上游 `itisyang/playerdemo` 提交 Pull Request
- 不直接向上游仓库推送
- 不请求上游维护者 review

### 远程仓库布局

| remote | 地址 | 用途 |
| --- | --- | --- |
| `origin` | `https://github.com/Hex4C59/LumenPlay.git` | 个人 fork，**所有改动推送到此** |
| `upstream` | `https://github.com/itisyang/playerdemo.git` | 上游原始仓库，**只读**，用于同步 |

`upstream` 仅用于获取上游更新（`git fetch upstream`），不向其推送。

### 提交信息格式

沿用仓库既有风格：英文 type 前缀 + 中文正文。

```
fix(ui): 接通主菜单动作、修复标题栏菜单与主窗口拖放
fix: 修正 Decoder 的 memset 未定义行为与 Qt 6.8 弃用 API
chore: 为 clangd 生成编译数据库，忽略构建产物
```

- type 常用：`feat`、`fix`、`chore`、`docs`、`refactor`
- scope 可选，标注影响范围，如 `fix(ui)`、`fix(audio)`
- 正文说明**为什么改**，而非重复代码做了什么
- 一个提交只做一件事；不相关改动拆成多个提交

### 网络代理

本机通过 `127.0.0.1:7897` 访问 GitHub。git 不会自动读取系统代理，
若 `git fetch/push` 报 443 超时，确认本仓库已配置：

```bash
git config http.proxy  http://127.0.0.1:7897
git config https.proxy http://127.0.0.1:7897
```

## 构建环境

| 项目 | 版本 / 路径 |
| --- | --- |
| Qt | 6.8.3 msvc2022_64，位于 `D:\Dev\SDKs\Qt\6.8.3\msvc2022_64` |
| 编译器 | MSVC 19.51（VS 2026），x64 |
| FFmpeg | 5.1 shared x64，DLL 放在 `bin/` |
| SDL2 | 2.26.2 x64，DLL 放在 `bin/` |
| 构建方式 | qmake + nmake（`lumenplay.pro`） |

回归遵循 [开发与验收约定](DEVELOPMENT.md)。在仓库根运行 `pwsh -NoProfile -File .\scripts\test.ps1`，加 `-BuildPlayer` 同时外置构建本次桌面程序。新增构建、样本和报告放在 `E:\Cache`，不使用仓内旧 exe 验证。原 `scripts/build.cmd` 默认写入 `build/` 和 `bin/`，不是回归入口。

可自动验证的新行为和缺陷先确认预期失败，再最小实现、重构和回归。存量基线可首次通过。按 AC 区分控件、真实解码与桌面证据，不用自动化替代开发者验收。

## 编辑器（Zed / clangd）

项目用 qmake，不产出 `compile_commands.json`，clangd 因此找不到
Qt / SDL2 / FFmpeg 头文件，编辑器会满屏报 `file not found`。

生成方式：

```bash
python scripts/gen-compile-commands.py
```

更换 Qt 版本时可设置 `QT_ROOT` 环境变量，构建和编译数据库脚本共用该路径。

## 代码约定

- 对外可见的注释用中文，与既有源码一致
- 不修改 `lib/ffmpeg`、`lib/SDL2` 中的第三方头文件与导入库
- `src/playback/decoder.h` 和 `src/playback/state.h` 中的结构体若含 `std::thread` 等非平凡类型，
  不要用 `memset` 整体清零（未定义行为），逐字段初始化

## OpenSpec 规格与变更管理

本仓库使用 OpenSpec 管理功能规格与变更，相关目录说明如下：

- [tests/](tests/AGENTS.md)：独立 Qt Test 目标与本地播放回归用例，执行入口见 [scripts/](scripts/AGENTS.md)。
- `openspec/`：纳入 Git 管理，包含 `config.yaml`、活动变更 `changes/`、现行规格 `specs/` 与历史归档 `changes/archive/`。
- `.agents/`：本地专用目录（已加入 `.gitignore`），包含本地 OpenSpec CLI（`.agents/node_modules/.bin/openspec.cmd`）与 7 个 OpenSpec 技能（`.agents/skills/openspec*`）。

在仓库根目录执行 OpenSpec 技能中的命令时，将 `openspec` 替换为 `.\.agents\node_modules\.bin\openspec.cmd`。保留 `openspec/AGENTS.md`，避免在仓库根目录重新初始化或强制覆盖。仅在开发者明确验收变更后，才同步现行规格并归档。
