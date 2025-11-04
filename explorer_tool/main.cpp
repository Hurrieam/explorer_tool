#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <atomic>
#include <sstream>
#include <io.h>
#include <fcntl.h>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

class RobustExplorerManager {
private:
    HWND m_hMainWnd;
    HWND m_hStatus;
    HWND m_hRestartBtn;
    HWND m_hKillBtn;
    HWND m_hRefreshBtn;
    HWND m_hAboutBtn;
    HWND m_hExitBtn;
    std::atomic<bool> m_bOperationInProgress;

public:
    RobustExplorerManager() : m_hMainWnd(nullptr), m_hStatus(nullptr),
        m_hRestartBtn(nullptr), m_hKillBtn(nullptr),
        m_hRefreshBtn(nullptr), m_hAboutBtn(nullptr),
        m_hExitBtn(nullptr), m_bOperationInProgress(false) {
    }

    // 安全的进程查找
    std::vector<DWORD> FindExplorerProcesses() {
        std::vector<DWORD> pids;
        HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);

        if (hSnapshot == INVALID_HANDLE_VALUE) {
            LogError(L"CreateToolhelp32Snapshot failed");
            return pids;
        }

        // 使用RAII确保句柄释放
        struct SnapshotGuard {
            HANDLE handle;
            SnapshotGuard(HANDLE h) : handle(h) {}
            ~SnapshotGuard() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
        } guard(hSnapshot);

        PROCESSENTRY32 pe = { sizeof(PROCESSENTRY32) };

        if (!Process32First(hSnapshot, &pe)) {
            LogError(L"Process32First failed");
            return pids;
        }

        do {
            if (_wcsicmp(pe.szExeFile, L"explorer.exe") == 0) {
                pids.push_back(pe.th32ProcessID);
            }
        } while (Process32Next(hSnapshot, &pe));

        return pids;
    }

    // 安全的进程终止
    bool KillExplorer() {
        auto pids = FindExplorerProcesses();
        if (pids.empty()) {
            LogInfo(L"No explorer processes found to kill");
            return true; // 没有进程也算成功
        }

        bool allKilled = true;
        const int maxRetries = 3;
        const DWORD waitTime = 1000; // 1秒

        for (DWORD pid : pids) {
            if (!KillProcessById(pid, maxRetries, waitTime)) {
                allKilled = false;
                LogError(L"Failed to kill explorer process: " + std::to_wstring(pid));
            }
        }

        // 验证所有进程都已终止
        auto remaining = FindExplorerProcesses();
        if (!remaining.empty()) {
            LogError(L"Some explorer processes still running: " + std::to_wstring(remaining.size()));
            return false;
        }

        return allKilled;
    }

    // 带重试的进程终止
    bool KillProcessById(DWORD pid, int maxRetries, DWORD waitTime) {
        for (int attempt = 0; attempt < maxRetries; ++attempt) {
            HANDLE hProcess = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_INFORMATION,
                FALSE, pid);
            if (!hProcess) {
                DWORD err = GetLastError();
                if (err == ERROR_INVALID_PARAMETER) { // 进程已退出
                    return true;
                }
                LogError(L"OpenProcess failed for PID: " + std::to_wstring(pid));
                continue;
            }

            // RAII确保进程句柄释放
            struct ProcessGuard {
                HANDLE handle;
                ProcessGuard(HANDLE h) : handle(h) {}
                ~ProcessGuard() { if (handle) CloseHandle(handle); }
            } guard(hProcess);

            BOOL terminated = TerminateProcess(hProcess, 0);

            if (terminated) {
                // 等待进程退出
                if (WaitForProcessExit(pid, waitTime)) {
                    return true;
                }
            }

            if (attempt < maxRetries - 1) {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
            }
        }

        return false;
    }

    // 等待进程退出
    bool WaitForProcessExit(DWORD pid, DWORD timeoutMs) {
        auto startTime = std::chrono::steady_clock::now();

        while (std::chrono::steady_clock::now() - startTime <
            std::chrono::milliseconds(timeoutMs)) {
            auto pids = FindExplorerProcesses();
            bool found = false;

            for (DWORD existingPid : pids) {
                if (existingPid == pid) {
                    found = true;
                    break;
                }
            }

            if (!found) {
                return true;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        return false;
    }

    // 安全的explorer启动
    bool StartExplorer() {
        SHELLEXECUTEINFO sei = { sizeof(SHELLEXECUTEINFO) };
        sei.lpFile = L"explorer.exe";
        sei.nShow = SW_SHOWNORMAL;
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;

        if (!ShellExecuteEx(&sei)) {
            LogError(L"ShellExecuteEx failed to start explorer");
            return false;
        }

        if (sei.hProcess) {
            // 等待explorer正常启动
            DWORD waitResult = WaitForSingleObject(sei.hProcess, 10000); // 10秒超时
            CloseHandle(sei.hProcess);

            if (waitResult == WAIT_OBJECT_0) {
                LogInfo(L"Explorer started successfully");
                return true;
            }
            else if (waitResult == WAIT_TIMEOUT) {
                LogWarning(L"Explorer start timeout, but process may be running");
                return true; // 超时也可能成功启动了
            }
        }

        return true; // 即使没有进程句柄，也可能启动成功
    }

    // 重启explorer
    bool RestartExplorer() {
        if (!KillExplorer()) {
            return false;
        }

        // 确保完全停止
        std::this_thread::sleep_for(std::chrono::seconds(2));

        // 清理残留
        auto remaining = FindExplorerProcesses();
        for (DWORD pid : remaining) {
            KillProcessById(pid, 1, 1000);
        }

        return StartExplorer();
    }

    // 异步重启操作
    void AsyncRestartExplorer() {
        if (m_bOperationInProgress.exchange(true)) {
            LogWarning(L"Operation already in progress");
            return;
        }

        std::thread([this]() {
            this->ThreadSafeRestart();
            }).detach();
    }

    // 线程安全的重启操作
    void ThreadSafeRestart() {
        try {
            UpdateStatus(L"正在安全重启 Explorer...");

            if (RestartExplorer()) {
                // 验证重启成功
                std::this_thread::sleep_for(std::chrono::seconds(3));
                auto newProcesses = FindExplorerProcesses();

                if (!newProcesses.empty()) {
                    UpdateStatus(L"Explorer 重启成功!");
                }
                else {
                    UpdateStatus(L"Explorer 可能启动失败");
                }
            }
            else {
                UpdateStatus(L"Explorer 重启失败，尝试紧急模式...");
                EmergencyRestart();
                std::this_thread::sleep_for(std::chrono::seconds(2));
                UpdateStatus(L"已执行紧急重启操作");
            }
        }
        catch (...) {
            LogError(L"Unknown exception during explorer restart");
            UpdateStatus(L"操作过程中发生异常");
        }

        m_bOperationInProgress = false;
        EnableControls(true);
    }

    // 紧急模式重启
    void EmergencyRestart() {
        // 发送重启消息到任务栏
        HWND hTaskbar = FindWindow(L"Shell_TrayWnd", NULL);
        if (hTaskbar) {
            PostMessage(hTaskbar, WM_COMMAND, 415, 0);
        }

        // 同时执行普通重启
        RestartExplorer();
    }

    // 显示关于信息
    void ShowAboutInfo() {
        std::wstring aboutText =
            L"Explorer 重启工具\n\n"
            L"版本: 2.0 (增强版)\n"
            L"作者: hurrieam\n"
            L"Copyright hurrieam (C) 2025\n\n"
            L"功能特性:\n"
            L"• 安全重启 Windows Explorer\n"
            L"• 强制终止无响应进程\n"
            L"• 实时状态监控\n"
            L"• 线程安全操作\n"
            L"• 异常恢复机制\n\n"
            L"改进的健壮性特性:\n"
            L"✓ 资源自动管理(RAII)\n"
            L"✓ 异常安全处理\n"
            L"✓ 操作超时控制\n"
            L"✓ 进程状态验证\n"
            L"✓ 线程安全UI更新";

        MessageBox(m_hMainWnd, aboutText.c_str(), L"关于 Explorer 重启工具", MB_ICONINFORMATION | MB_OK);
    }

    // 退出程序
    void ExitProgram() {
        if (m_bOperationInProgress) {
            if (MessageBox(m_hMainWnd,
                L"当前有操作正在进行中，确定要退出吗？",
                L"确认退出",
                MB_YESNO | MB_ICONQUESTION) == IDYES) {
                DestroyWindow(m_hMainWnd);
            }
        }
        else {
            DestroyWindow(m_hMainWnd);
        }
    }

    // 日志功能
    void LogError(const std::wstring& message) {
        OutputDebugString((L"ERROR: " + message + L"\n").c_str());
    }

    void LogWarning(const std::wstring& message) {
        OutputDebugString((L"WARNING: " + message + L"\n").c_str());
    }

    void LogInfo(const std::wstring& message) {
        OutputDebugString((L"INFO: " + message + L"\n").c_str());
    }

    // UI更新（线程安全）
    void UpdateStatus(const std::wstring& status) {
        if (m_hStatus) {
            PostMessage(m_hMainWnd, WM_USER + 100, 0, (LPARAM)new std::wstring(status));
        }
    }

    // 处理自定义UI更新消息
    void HandleStatusUpdate(const std::wstring& status) {
        if (m_hStatus) {
            SetWindowText(m_hStatus, status.c_str());
        }
    }

    // 启用/禁用控件（线程安全）
    void EnableControls(bool enable) {
        PostMessage(m_hMainWnd, WM_USER + 101, (WPARAM)enable, 0);
    }

    // 处理控件启用/禁用消息
    void HandleEnableControls(bool enable) {
        if (m_hRestartBtn) EnableWindow(m_hRestartBtn, enable);
        if (m_hKillBtn) EnableWindow(m_hKillBtn, enable);
        if (m_hRefreshBtn) EnableWindow(m_hRefreshBtn, enable);
        if (m_hAboutBtn) EnableWindow(m_hAboutBtn, enable);
        if (m_hExitBtn) EnableWindow(m_hExitBtn, enable);
    }

    // 创建GUI界面
    bool CreateGUI() {
        HINSTANCE hInstance = GetModuleHandle(NULL);

        // 注册窗口类
        WNDCLASSEX wc = { sizeof(WNDCLASSEX) };
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszClassName = L"RobustExplorerRestarter";
        wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);

        if (!RegisterClassEx(&wc)) {
            return false;
        }

        // 创建主窗口 - 增加高度以容纳退出按钮
        m_hMainWnd = CreateWindowEx(
            0, L"RobustExplorerRestarter", L"Explorer 重启工具 v2.0",
            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
            CW_USEDEFAULT, CW_USEDEFAULT, 450, 350,
            NULL, NULL, hInstance, this
        );

        if (!m_hMainWnd) return false;

        // 创建子控件
        CreateWindow(L"STATIC", L"Windows Explorer 重启工具 - 增强版",
            WS_VISIBLE | WS_CHILD | SS_CENTER,
            10, 15, 420, 20, m_hMainWnd, NULL, hInstance, NULL);

        CreateWindow(L"STATIC", L"当资源管理器卡死或无响应时使用此工具",
            WS_VISIBLE | WS_CHILD | SS_CENTER,
            10, 40, 420, 20, m_hMainWnd, NULL, hInstance, NULL);

        m_hRestartBtn = CreateWindow(L"BUTTON", L"安全重启 Explorer",
            WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON,
            50, 70, 340, 35, m_hMainWnd,
            (HMENU)1, hInstance, NULL);

        m_hKillBtn = CreateWindow(L"BUTTON", L"强制终止 Explorer",
            WS_VISIBLE | WS_CHILD,
            50, 115, 340, 35, m_hMainWnd,
            (HMENU)2, hInstance, NULL);

        m_hRefreshBtn = CreateWindow(L"BUTTON", L"刷新状态",
            WS_VISIBLE | WS_CHILD,
            50, 160, 165, 30, m_hMainWnd,
            (HMENU)3, hInstance, NULL);

        m_hAboutBtn = CreateWindow(L"BUTTON", L"关于",
            WS_VISIBLE | WS_CHILD,
            235, 160, 155, 30, m_hMainWnd,
            (HMENU)4, hInstance, NULL);

        m_hExitBtn = CreateWindow(L"BUTTON", L"退出程序",
            WS_VISIBLE | WS_CHILD,
            50, 200, 340, 35, m_hMainWnd,
            (HMENU)5, hInstance, NULL);

        m_hStatus = CreateWindow(L"STATIC", L"就绪 - 点击刷新状态查看当前状态",
            WS_VISIBLE | WS_CHILD | SS_CENTER | SS_SUNKEN,
            10, 245, 420, 40, m_hMainWnd,
            NULL, hInstance, NULL);

        // 版权信息
        CreateWindow(L"STATIC", L"Copyright hurrieam (C) 2025",
            WS_VISIBLE | WS_CHILD | SS_CENTER,
            10, 295, 420, 20, m_hMainWnd, NULL, hInstance, NULL);

        ShowWindow(m_hMainWnd, SW_SHOW);
        UpdateWindow(m_hMainWnd);

        return true;
    }

    // 窗口过程
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
        RobustExplorerManager* pThis = nullptr;

        if (uMsg == WM_NCCREATE) {
            CREATESTRUCT* pCreate = (CREATESTRUCT*)lParam;
            pThis = (RobustExplorerManager*)pCreate->lpCreateParams;
            SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)pThis);
        }
        else {
            pThis = (RobustExplorerManager*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
        }

        if (pThis) {
            return pThis->HandleMessage(hwnd, uMsg, wParam, lParam);
        }

        return DefWindowProc(hwnd, uMsg, wParam, lParam);
    }

    LRESULT HandleMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
        switch (uMsg) {
        case WM_COMMAND: {
            if (m_bOperationInProgress && LOWORD(wParam) != 4 && LOWORD(wParam) != 5) {
                MessageBeep(MB_ICONWARNING);
                return 0;
            }

            int id = LOWORD(wParam);
            switch (id) {
            case 1: // 安全重启
                EnableControls(false);
                AsyncRestartExplorer();
                break;

            case 2: // 强制终止
                EnableControls(false);
                std::thread([this]() {
                    this->ThreadSafeKill();
                    }).detach();
                break;

            case 3: // 刷新状态
                UpdateExplorerStatus();
                break;

            case 4: // 关于
                ShowAboutInfo();
                break;

            case 5: // 退出程序
                ExitProgram();
                break;
            }
            break;
        }

        case WM_USER + 100: // 状态更新消息
        {
            std::wstring* pStatus = (std::wstring*)lParam;
            if (pStatus) {
                HandleStatusUpdate(*pStatus);
                delete pStatus;
            }
        }
        break;

        case WM_USER + 101: // 控件启用/禁用消息
            HandleEnableControls(wParam != 0);
            break;

        case WM_CLOSE:
            ExitProgram();
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProc(hwnd, uMsg, wParam, lParam);
        }
        return 0;
    }

    void ThreadSafeKill() {
        try {
            UpdateStatus(L"正在强制终止 Explorer...");
            if (KillExplorer()) {
                UpdateStatus(L"Explorer 已终止");
            }
            else {
                UpdateStatus(L"终止失败或没有运行中的 Explorer");
            }
        }
        catch (...) {
            UpdateStatus(L"操作过程中发生异常");
        }
        EnableControls(true);
    }

    void UpdateExplorerStatus() {
        auto pids = FindExplorerProcesses();
        if (!pids.empty()) {
            UpdateStatus(L"Explorer 运行中 (" + std::to_wstring(pids.size()) + L" 个进程)");
        }
        else {
            UpdateStatus(L"Explorer 未运行");
        }
    }

    // 消息循环
    int Run() {
        MSG msg;
        while (GetMessage(&msg, NULL, 0, 0)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        return (int)msg.wParam;
    }
};

// 防止多个实例运行
bool IsAlreadyRunning() {
    HANDLE hMutex = CreateMutex(NULL, TRUE, L"RobustExplorerRestarterTool");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(hMutex);
        return true;
    }
    return false;
}

// 命令行接口
int RunCommandLine(int argc, wchar_t* argv[]) {
    RobustExplorerManager manager;

    if (argc > 1) {
        std::wstring cmd = argv[1];

        if (cmd == L"/restart" || cmd == L"-r") {
            wprintf(L"正在重启 Explorer...\n");
            if (manager.RestartExplorer()) {
                wprintf(L"Explorer 重启成功!\n");
                return 0;
            }
            else {
                wprintf(L"重启失败，尝试紧急模式...\n");
                manager.EmergencyRestart();
                wprintf(L"已执行紧急重启操作\n");
                return 1;
            }
        }
        else if (cmd == L"/kill" || cmd == L"-k") {
            wprintf(L"正在终止 Explorer...\n");
            if (manager.KillExplorer()) {
                wprintf(L"Explorer 已终止\n");
                return 0;
            }
            else {
                wprintf(L"终止失败\n");
                return 1;
            }
        }
        else if (cmd == L"/start" || cmd == L"-s") {
            wprintf(L"正在启动 Explorer...\n");
            if (manager.StartExplorer()) {
                wprintf(L"Explorer 启动成功!\n");
                return 0;
            }
            else {
                wprintf(L"启动失败\n");
                return 1;
            }
        }
        else if (cmd == L"/status" || cmd == L"-st") {
            auto pids = manager.FindExplorerProcesses();
            if (pids.size() > 0) {
                wprintf(L"Explorer 正在运行 (%zu 个进程)\n", pids.size());
                return 0;
            }
            else {
                wprintf(L"Explorer 未运行\n");
                return 1;
            }
        }
        else if (cmd == L"/help" || cmd == L"-h" || cmd == L"/?") {
            wprintf(L"Explorer 重启工具 v2.0 - Copyright hurrieam (C) 2025\n\n");
            wprintf(L"使用方法:\n");
            wprintf(L"  explorer_tool.exe           - 启动图形界面\n");
            wprintf(L"  explorer_tool.exe /restart  - 安全重启 Explorer\n");
            wprintf(L"  explorer_tool.exe /kill     - 强制终止 Explorer\n");
            wprintf(L"  explorer_tool.exe /start    - 启动 Explorer\n");
            wprintf(L"  explorer_tool.exe /status   - 显示 Explorer 状态\n");
            wprintf(L"  explorer_tool.exe /help     - 显示此帮助信息\n");
            return 0;
        }
        else {
            wprintf(L"未知参数: %s\n", cmd.c_str());
            wprintf(L"使用 /help 查看可用参数\n");
            return 1;
        }
    }
    else {
        // 没有参数，启动GUI
        if (!IsAlreadyRunning()) {
            if (manager.CreateGUI()) {
                return manager.Run();
            }
            else {
                MessageBox(NULL, L"创建图形界面失败!", L"错误", MB_ICONERROR);
                return 1;
            }
        }
        else {
            MessageBox(NULL, L"程序已经在运行中!", L"Explorer 重启工具", MB_ICONINFORMATION);
            return 0;
        }
    }
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    // 解析命令行参数
    int argc;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    int result = 0;

    // 只有在命令行模式下才附加控制台
    if (argc > 1) {
        // 附加到父进程的控制台，或者创建新的控制台
        if (AttachConsole(ATTACH_PARENT_PROCESS) || AllocConsole()) {
            // 重定向标准输出
            HANDLE hStdOut = GetStdHandle(STD_OUTPUT_HANDLE);
            if (hStdOut != INVALID_HANDLE_VALUE) {
                int fd = _open_osfhandle((intptr_t)hStdOut, _O_TEXT);
                if (fd != -1) {
                    FILE* fp = _fdopen(fd, "w");
                    if (fp) {
                        *stdout = *fp;
                        setvbuf(stdout, NULL, _IONBF, 0);
                    }
                }
            }

            // 重定向标准错误
            HANDLE hStdErr = GetStdHandle(STD_ERROR_HANDLE);
            if (hStdErr != INVALID_HANDLE_VALUE) {
                int fd = _open_osfhandle((intptr_t)hStdErr, _O_TEXT);
                if (fd != -1) {
                    FILE* fp = _fdopen(fd, "w");
                    if (fp) {
                        *stderr = *fp;
                        setvbuf(stderr, NULL, _IONBF, 0);
                    }
                }
            }
        }
    }

    try {
        result = RunCommandLine(argc, argv);
    }
    catch (...) {
        if (argc > 1) {
            wprintf(L"程序发生异常\n");
        }
        else {
            MessageBox(NULL, L"程序发生异常，正在尝试紧急重启 Explorer...",
                L"错误", MB_ICONERROR);
        }
        RobustExplorerManager manager;
        manager.EmergencyRestart();
        result = -1;
    }

    // 如果是命令行模式，等待用户按键后关闭控制台
    if (argc > 1) {
        wprintf(L"\n按任意键退出...");
        _getwch(); // 等待按键
        FreeConsole(); // 释放控制台
    }

    if (argv) {
        LocalFree(argv);
    }
    return result;
}