#pragma once
#include <windows.h>
#include <string>
#include <memory>

namespace shell {
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
enum class Action {
    Restart = 101,
    Start,
    Stop
};
enum class State {
    Running,
    Stopped,
    Unknown
};
struct Status {
    State state;
    DWORD pid = 0;
    DWORD error = 0;
};
struct Result {
    int code;
    std::wstring message;
};

inline std::wstring path() {
    wchar_t dir[MAX_PATH];
    UINT n = GetWindowsDirectoryW(dir, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return {};
    return std::wstring(dir) + L"\\explorer.exe";
}

// Bind the shell window to a verified process handle before changing anything.
inline Status inspect(Handle *target = nullptr) {
    HWND window = GetShellWindow();
    if (!window)
        return {State::Stopped};
    DWORD pid = 0;
    if (!GetWindowThreadProcessId(window, &pid) || !pid)
        return {State::Unknown, 0, ERROR_INVALID_WINDOW_HANDLE};
    DWORD rights = PROCESS_QUERY_LIMITED_INFORMATION;
    if (target)
        rights |= SYNCHRONIZE | PROCESS_TERMINATE;
    Handle process(OpenProcess(rights, FALSE, pid), CloseHandle);
    if (!process)
        return {State::Unknown, pid, GetLastError()};
    wchar_t image[MAX_PATH];
    DWORD size = MAX_PATH;
    if (!QueryFullProcessImageNameW(process.get(), 0, image, &size))
        return {State::Unknown, pid, GetLastError()};
    DWORD current = 0;
    if (_wcsicmp(image, path().c_str()) || GetShellWindow() != window ||
        !GetWindowThreadProcessId(window, &current) || current != pid)
        return {State::Unknown, pid, ERROR_INVALID_DATA};
    if (target)
        *target = std::move(process);
    return {State::Running, pid};
}

inline Result failure(const wchar_t *reason, DWORD error) {
    return {1, std::wstring(reason) + L"（错误 " + std::to_wstring(error) + L"）"};
}

inline Result start() {
    const auto status = inspect();
    if (status.state == State::Running)
        return {0, L"桌面外壳已在运行"};
    if (status.state == State::Unknown)
        return failure(L"无法确认桌面状态", status.error);
    const auto exe = path();
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION pi{};
    if (exe.empty())
        return failure(L"找不到 Windows 目录", ERROR_PATH_NOT_FOUND);
    if (!CreateProcessW(exe.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &pi))
        return failure(L"无法启动资源管理器", GetLastError());
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    for (int i = 0; i < 100; ++i) {
        Sleep(100);
        if (inspect().state == State::Running)
            return {0, L"资源管理器已启动"};
    }
    return {1, L"启动超时，请刷新状态后重试"};
}

inline Result execute(Action action, DWORD expectedPid = 0) {
    Handle lock(CreateMutexW(nullptr, FALSE, L"Local\\ExplorerTool.Operation"), CloseHandle);
    if (!lock)
        return failure(L"无法创建操作锁", GetLastError());
    if (GetLastError() == ERROR_ALREADY_EXISTS)
        return {1, L"另一项操作正在进行，请稍后重试"};
    if (action == Action::Start)
        return start();

    Handle process(nullptr, CloseHandle);
    auto status = inspect(&process);
    if (status.state == State::Unknown)
        return failure(L"无法验证或访问桌面外壳", status.error);
    if (expectedPid && expectedPid != status.pid)
        return {1, L"桌面进程已变化，请重新确认操作"};
    if (status.state == State::Stopped)
        return action == Action::Restart ? start() : Result{0, L"桌面外壳已停止"};

    if (!TerminateProcess(process.get(), 0))
        return failure(L"终止失败", GetLastError());
    const DWORD originalPid = status.pid;
    DWORD wait = WaitForSingleObject(process.get(), 5000);
    if (wait != WAIT_OBJECT_0)
        return failure(L"等待进程退出失败", wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError());

    // Windows may restore the shell itself. Never terminate the replacement.
    for (int i = 0; i < 15; ++i) {
        Sleep(100);
        status = inspect();
        if (status.state == State::Running && status.pid != originalPid)
            break;
    }
    if (action == Action::Stop) {
        if (status.state == State::Stopped)
            return {0, L"桌面外壳已停止，可点击启动恢复"};
        if (status.state == State::Unknown)
            return failure(L"无法验证终止结果", status.error);
        return {1, L"原进程已退出，系统已恢复桌面外壳"};
    }
    auto result = start();
    if (!result.code)
        result.message = L"资源管理器已重启";
    return result;
}
} // namespace shell
