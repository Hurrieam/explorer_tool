# Explorer 重启工具 (explorer_tool)

一个使用纯Windows API开发的健壮、人性化的Windows Explorer重启工具，在Explorer卡死时也能轻松打开和使用。

## 功能特性

### 🚀 核心功能
- **安全重启 Explorer** - 完整的重启流程，终止后自动启动
- **强制终止 Explorer** - 仅终止不重启，用于特殊情况
- **实时状态监控** - 显示Explorer当前运行状态
- **紧急重启模式** - 在普通重启失败时的备用方案

### 🛡️ 健壮性设计
- **资源自动管理** - 使用RAII模式确保资源正确释放
- **异常安全处理** - 完整的异常处理机制
- **操作超时控制** - 防止操作无限期挂起
- **进程状态验证** - 操作后验证执行结果
- **线程安全操作** - 多线程环境下的安全保护

### 🎯 用户体验
- **双模式运行** - 图形界面和命令行两种使用方式
- **无黑框干扰** - GUI模式下不显示控制台窗口
- **操作状态反馈** - 实时显示操作进度和结果
- **智能退出保护** - 操作中退出需要确认，防止误操作
- **多实例防护** - 防止程序重复启动

## 使用方法

### 图形界面模式
直接双击 `explorer_tool.exe` 启动图形界面：

```
explorer_tool.exe
```

### 命令行模式
支持多种命令行参数：

```
# 安全重启 Explorer
explorer_tool.exe /restart

# 强制终止 Explorer
explorer_tool.exe /kill

# 启动 Explorer
explorer_tool.exe /start

# 显示 Explorer 状态
explorer_tool.exe /status

# 显示帮助信息
explorer_tool.exe /help
```

## 技术特点

### 架构设计
- **纯Windows API** - 无额外依赖，兼容性好
- **C++标准库** - 使用现代C++特性
- **多线程安全** - 异步操作不阻塞UI
- **消息驱动** - 线程间安全通信

### 错误处理
- **分级日志系统** - 详细的调试信息输出
- **优雅降级** - 主方案失败时使用备用方案
- **用户反馈** - 清晰的操作状态提示
- **异常恢复** - 崩溃前尝试紧急恢复

## 编译说明

### 环境要求
- Windows 7 或更高版本
- Visual Studio 2019+ 或 MinGW
- C++17 支持

### 编译命令
```bash
# 使用MSVC编译
cl explorer_tool.cpp /Fe:explorer_tool.exe user32.lib shell32.lib advapi32.lib

# 使用MinGW编译
g++ -o explorer_tool.exe explorer_tool.cpp -luser32 -lshell32 -ladvapi32 -std=c++17
```

## 项目结构

```
explorer_tool/
├── explorer_tool.cpp    # 主程序源代码
├── README.md           # 项目说明文档
└── explorer_tool.exe   # 编译后的可执行文件
```

## 版权信息

**Copyright hurrieam (C) 2025**

## 版本历史

### v2.0 (增强版)
- 添加退出程序按钮
- 改进控制台窗口管理
- 增强异常处理机制
- 优化用户界面布局

### v1.0 (基础版)
- 基础Explorer重启功能
- 图形界面和命令行支持
- 基本的健壮性特性

## 适用场景

- Windows Explorer无响应或卡死
- 桌面图标或任务栏异常
- 文件资源管理器崩溃
- 系统界面刷新问题

## 注意事项

- 程序需要管理员权限以终止系统进程
- 重启Explorer会暂时影响桌面和任务栏
- 建议保存所有工作后再进行操作

---

*使用纯Windows API开发，兼容性好，运行稳定可靠*
```