# Explorer 重启工具

用于查询、重启、停止和恢复当前 Windows 桌面的资源管理器外壳。适合任务栏无响应、桌面图标消失或 Explorer 崩溃后没有自动恢复的情况。

![工具窗口，显示外壳运行状态、进程 ID 和操作按钮](docs/preview.png)

> **重启和强制终止都会直接结束外壳进程。** 桌面和任务栏可能暂时消失，文件夹窗口可能关闭，复制或移动可能中断。请先保存工作并等待文件操作完成。

## 快速使用

1. 按下方说明编译，双击 `x64\Release\explorer_tool.exe`。建议在需要修复的用户桌面中以普通权限运行。
2. 查看状态和进程 ID。工具每 2.5 秒刷新一次，也可以点击 **刷新**。运行中表示找到了外壳进程，不代表它仍能响应操作。
3. 桌面卡住时，点击 **重启资源管理器** 并确认。若显示 **已停止**，点击 **启动** 即可恢复。
4. 只有希望暂时关闭外壳时才使用 **强制终止**。工具窗口会保留，Windows 也可能自行恢复外壳。

支持 Tab 和 Shift+Tab 切换按钮，空格或 Enter 执行。操作期间暂时禁止关闭窗口。再次启动图形界面会尝试激活已有窗口。

### 桌面消失后如何恢复

按 **Ctrl+Shift+Esc** 打开任务管理器，选择 **运行新任务**（部分版本位于 **文件** 菜单），输入 `explorer.exe` 并确认。也可以在此输入工具的完整路径打开界面。

## 构建

目标环境为 Windows 10 1703 及以上或 Windows 11，使用 Win32 和 GDI+。项目配置为 C++17、Unicode、UTF-8 源文件和 Windows 子系统。

安装 Visual Studio 或 Build Tools，选择 **使用 C++ 的桌面开发**，确保包含 **MSVC v145** 和 Windows SDK 10.0。打开 `explorer_tool.sln`，选择 `Release | x64`，生成解决方案。也可在 Visual Studio Developer PowerShell 中从仓库根目录执行：

```powershell
msbuild .\explorer_tool.sln /m /p:Configuration=Release /p:Platform=x64
.\x64\Release\explorer_tool.exe
```

解决方案平台可选 `x64` 和 `x86`，后者映射到项目的 `Win32`，输出在 `Release\`。调试构建将 `Release` 换成 `Debug`。若提示 MSB8020，请检查 v145 工具集是否安装。

## 命令行

无参数时打开图形界面。每次只接受一个参数，区分大小写。**命令行重启和终止直接执行，不弹出确认框。**

| 参数 | 简写 | 行为 |
| --- | --- | --- |
| `/status` | `-st` | 查询当前桌面外壳，运行时输出 PID |
| `/start` | `-s` | 启动外壳，已运行时直接返回成功 |
| `/restart` | `-r` | 强制终止后恢复外壳，已停止时直接启动 |
| `/kill` | `-k` | 强制终止外壳，已停止时直接返回成功 |
| `/help` | `-h`、`/?` | 输出帮助 |

程序使用 Windows 子系统。PowerShell 中可用管道等待输出，脚本需要可靠获取退出码时使用 `Start-Process -Wait`。

```powershell
$exe = '.\x64\Release\explorer_tool.exe'
& $exe /help | Out-String
$p = Start-Process -FilePath $exe -ArgumentList '/status' -Wait -PassThru -RedirectStandardOutput .\status.txt
Get-Content .\status.txt -Encoding UTF8
$p.ExitCode
```

重定向输出采用 UTF-8。命令完成后直接退出，无需按键。

| 退出码 | 含义 |
| --- | --- |
| `0` | 操作成功、帮助已输出或查询到运行中的外壳 |
| `1` | 查询时外壳未运行、无法验证状态、操作失败或已有操作进行中。请结合输出判断 |
| `2` | 未知参数或参数过多 |

## 工作原理与限制

- 通过 `GetShellWindow` 定位当前桌面的外壳，核对进程路径是否为 Windows 目录下的 `explorer.exe`。不会按名称批量结束其他用户或独立文件夹窗口的进程。因此单个文件夹窗口卡死时，重启桌面外壳未必有效。
- 如果显示 **状态未知**，可能是权限不足、使用了其他桌面外壳或进程正在切换。请稍后刷新，检查错误码和当前登录环境。没有交互桌面的会话可能显示 **已停止**。
- 图形界面和命令行共享会话内的操作锁。终止后最多等待原进程退出 5 秒，再观察约 1.5 秒。如果 Windows 已自动恢复，重启会接受新进程，终止会提示未保持停止并返回 `1`。
- 启动后最多等待约 10 秒确认外壳出现。超时后先刷新状态，仍无桌面时使用任务管理器恢复。

## 测试

从仓库根目录运行只读冒烟测试，检查帮助、状态、别名、参数错误、退出码和 UTF-8 输出：

```powershell
.\tests\smoke.ps1
.\tests\smoke.ps1 -Exe .\Release\explorer_tool.exe
```

测试不会启动、重启或终止 Explorer。需要验证完整流程时，建议使用可还原的 Windows 虚拟机，确认取消操作后 PID 不变、重启后桌面恢复且 PID 更新、停止后可重新启动，并检查系统自动恢复时的提示。

## 项目结构

| 文件 | 职责 |
| --- | --- |
| `explorer_tool.sln`、`explorer_tool/explorer_tool.vcxproj` | 解决方案和构建配置 |
| `explorer_tool/main.cpp` | 窗口消息、异步任务、命令行和程序入口 |
| `explorer_tool/shell.h` | 外壳识别、进程操作和结果验证 |
| `explorer_tool/view.h` | 布局、主题颜色和 GDI+ 绘制 |
| `tests/smoke.ps1` | 只读命令行测试 |

Copyright hurrieam (C) 2025
