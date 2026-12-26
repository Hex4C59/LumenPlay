# Tasks

## 1. 规范与入口

- [x] 1.1 AC-01～05：编写 `DEVELOPMENT.md` 与索引，核对 OpenSpec 实际加载的测试和交付规则。
- [x] 1.2 AC-01：提供外置 qmake 测试目标和 `scripts/test.ps1`，生成独立本地样本并检查必测结果与超时。

## 2. 存量回归

- [x] 2.1 AC-02：用 `playlistRequests` 验证空列表、不支持的文件、扩展名大小写、去重和播放请求。
- [x] 2.2 AC-03：用 `seekPreviewAndStop`、`muteRestore` 验证拖动、后台更新、释放、停止和音量恢复。
- [x] 2.3 AC-04：用 `decodeStopErrorReplay` 验证本次有效帧、停止、错误和同一控制器重播，保证失败也能清理。

## 3. 验证与交付

- [x] 3.1 AC-01～04：连续两次运行默认入口，验证隔离、报告和异常退出；检查缺依赖、空或跳过的结果、失败及超时。
- [x] 3.2 AC-05：运行 `scripts/test.ps1 -BuildPlayer`，用原工程在外置目录完成与 `scripts/build.cmd` 对应的 Release 构建，输出手验程序与样本位置。
- [x] 3.3 AC-05：Windows 桌面手验已由开发者确认完成。
- [x] 3.4 AC-01～05：自审范围、检查工作树、严格校验变更，按编号记录证据和剩余项。

开发者最终验收与归档不属于自动化任务。只有约定验证完成并明确 Accepted 后才同步和归档。

## 2026-12-26 本地验证记录

Windows 11 x64，MSVC Release，Qt Test 6.8.3。当前工作树包含开发者原有的改名、控件和音频修改；本次未改 `src/`、`lib/`、`lumenplay.pro` 或原构建脚本。`git diff --check`、本地文档链接核查及 `.\.agents\node_modules\.bin\openspec.cmd validate establish-local-playback-regression --strict --no-interactive` 通过。`instructions tasks` 和 `instructions apply` 已确认加载新增约定。

### AC-01～04 自动化通过

- `pwsh -NoProfile -File .\scripts\test.ps1` 连续两轮退出 0，运行 ID `522e015a54c3421cae99957dd07819b0`、`d13aa533c8df4d23b7f39b9b875419a9`。加 `-BuildPlayer` 退出 0，ID `41af6ca28d2f45099a910e0d161f6696`。每轮均有独立 `E:\Cache\TestResults\LumenPlay\<ID>\regression.xml` 和 `regression.txt`，样本在 `E:\Cache\Temp\LumenPlay\<ID>`。
- 每轮均实跑 2.1～2.3 的四项测试、零失败、零跳过，另有初始化和清理。AC-04 实测两次得到 320×180 非空视频帧，期间无效文件产生错误并结束。`invalid.mp4` 的 `moov atom not found` 是预期结果。测试前后用户配置均不存在。
- AC-01 负向核对：无效 `QT_ROOT` 退出 1；初次构建因 Git 的 `link.exe` 被优先调用而失败，脚本返回 1，改为优先使用 MSVC 目录后通过。空样本目录单跑解码测试触发文件断言，退出 1。在独立 PowerShell 进程调用脚本函数，缺失、空白、零业务用例、跳过和失败报告均被拒绝；超时样例只结束自己启动的子进程。
- 非阻断提示：offscreen 报字体目录及 `propagateSizeHints` 警告；部署时缺翻译目录索引，本次不部署翻译。未据此判断真实字体、音频或翻译质量。

### AC-05 桌面验证与开发者验收

实际使用 `E:\Cache\Build\LumenPlay\player\bin\LumenPlay.exe`；该次生成的 H.264/AAC 短片和 PCM WAV 各 12 秒。窗口截图见 `E:\Cache\TestResults\LumenPlay\c51e699fd97f42bb8b8754cb59dfe73c\`，样本在同 ID 的 `Temp` 目录。通过 Windows 窗口操作并查看截图，未把脚本模拟按键当成人工验收。

| 步骤 | 结果和证据 |
| --- | --- |
| 出画、暂停、恢复 | `playback.png` 可见测试图。暂停按钮使 `stillA.png` 和 `stillB.png` 间隔超过一秒保持相同，恢复后 `moving.png` 变化。首次窗口模拟空格未观察到暂停，不能据此判断物理键盘行为。 |
| 拖动 | `preview4.png` 中画面停在 8 秒，预览为 4 秒；释放后 `sought4.png` 为 4 秒，恢复后 `afterSeekPlay.png` 继续前进。 |
| 静音、全屏 | `muted.png` 和 `unmuted.png` 显示音量归零再恢复。`fullcheck.png` 为全屏图，Esc 后视频区由 2560×1440 回到 646×367，`restoredWindow.png` 可见控件。 |
| 纯音频与结束 | `toneStarted.png` 无旧视频残留，进度前进；`toneEnd.png` 显示时间归零，进度条禁用。 |
| 播放中关闭 | `playingClose.png` 显示重新打开短片后出画，关闭后本次 PID 退出，未取得数值退出码。 |

上述是 Agent 当时可观察的范围：未直接试听设备，首次模拟空格未据此判定实体键盘行为。第二次桌面启动被自动模式拦截，未重试；仅含本轮样本的手验配置已移到证据目录。

**开发者验收（Accepted）**：开发者随后确认 AC-05 人工验收已完成，授权提交、合并和推送。未提供输出设备型号或逐项听感记录，不补写未提供的细节。
