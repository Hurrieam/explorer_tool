#include "shell.h"
#include <shellapi.h>
#include <future>
#include <vector>
#include "view.h"
#pragma comment(lib, "shell32.lib")

namespace {
using shell::Action;
constexpr wchar_t title[] = L"Explorer 重启工具";
constexpr wchar_t windowClass[] = L"RobustExplorerRestarter";
constexpr DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;

class Window {
    HWND hwnd{};
    UINT dpi = 96;
    HWND hot{};
    shell::Status status{shell::State::Unknown};
    shell::Result feedback{0, L"重启前请先完成文件复制或移动"};
    std::future<shell::Result> task;

    int px(int n) const {
        return MulDiv(n, dpi, 96);
    }

    void layout(int x, int y, UINT flags) {
        RECT r{0, 0, px(view::width), px(view::height)};
        AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
        SetWindowPos(hwnd, nullptr, x, y, r.right - r.left, r.bottom - r.top,
                     flags | SWP_NOZORDER | SWP_NOACTIVATE);
        for (auto &c : view::controls)
            MoveWindow(GetDlgItem(hwnd, c.id), px(c.x), px(c.y), px(c.w), px(c.h), TRUE);
        InvalidateRect(hwnd, nullptr, TRUE);
    }

    void update() {
        bool busy = task.valid();
        if (!busy)
            status = shell::inspect();
        for (auto &c : view::controls) {
            bool enabled = !busy || c.id == view::about;
            if (c.id == int(Action::Start))
                enabled &= status.state == shell::State::Stopped;
            if (c.id == int(Action::Stop))
                enabled &= status.state == shell::State::Running;
            if (c.id == int(Action::Restart))
                enabled &= status.state != shell::State::Unknown;
            EnableWindow(GetDlgItem(hwnd, c.id), enabled);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void command(int id) {
        if (id == view::about) {
            MessageBoxW(hwnd,
                        L"Explorer 重启工具\nCopyright hurrieam (C) 2025\n\n"
                        L"管理当前桌面的 Windows Explorer 外壳。\n"
                        L"桌面消失时，可使用任务管理器运行 explorer.exe。",
                        title, MB_ICONINFORMATION);
            return;
        }
        if (task.valid())
            return;
        if (id == view::quit) {
            DestroyWindow(hwnd);
            return;
        }
        if (id == view::refresh) {
            feedback = {0, L"已刷新桌面外壳状态"};
            update();
            return;
        }
        if (id < 101 || id > 103)
            return;
        Action action = Action(id);
        const DWORD expectedPid = status.pid;
        if (action == Action::Restart && status.state == shell::State::Stopped)
            action = Action::Start;
        if (action != Action::Start) {
            if (status.state != shell::State::Running)
                return;
            const wchar_t *prompt =
                action == Action::Stop
                    ? L"强制终止资源管理器？\n\n桌面和任务栏可能消失，文件操作可能中断。\n可在本窗口点击“启动"
                      L"”恢复。"
                    : L"重启资源管理器？\n\n将强制结束桌面外壳并重新启动。正在复制或移动的文件可能受到影响。";
            if (MessageBoxW(hwnd, prompt, title, MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
                return;
        }
        try {
            task = std::async(std::launch::async, shell::execute, action, expectedPid);
            feedback = {0, L"正在处理，请稍候…"};
        } catch (...) {
            feedback = {1, L"无法创建后台任务"};
        }
        update();
    }

    void tick() {
        if (task.valid()) {
            if (task.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return;
            try {
                feedback = task.get();
            } catch (...) {
                feedback = {1, L"操作异常，请检查桌面状态"};
            }
            update();
            SetFocus(GetDlgItem(hwnd, status.state == shell::State::Stopped ? 102 : 101));
        }
        POINT pt{};
        GetCursorPos(&pt);
        HWND next = WindowFromPoint(pt);
        if (!IsChild(hwnd, next))
            next = nullptr;
        if (next != hot) {
            if (hot)
                InvalidateRect(hot, nullptr, FALSE);
            hot = next;
            if (hot)
                InvalidateRect(hot, nullptr, FALSE);
        }
    }

    template <class Draw> void paint(HDC dc, RECT area, Draw draw) {
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bitmap = CreateCompatibleBitmap(dc, area.right, area.bottom);
        auto old = SelectObject(mem, bitmap);
        {
            Gdiplus::Graphics graphics(mem);
            graphics.SetPageUnit(Gdiplus::UnitPixel);
            graphics.ScaleTransform(dpi / 96.f, dpi / 96.f);
            draw(graphics);
        }
        BitBlt(dc, 0, 0, area.right, area.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bitmap);
        DeleteDC(mem);
    }

    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
        case WM_CREATE:
            dpi = GetDpiForWindow(hwnd);
            for (auto &c : view::controls)
                if (!CreateWindowW(L"BUTTON", c.title, WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, 0,
                                   0, 0, 0, hwnd, HMENU(INT_PTR(c.id)), GetModuleHandleW(nullptr), nullptr))
                    return -1;
            layout(0, 0, SWP_NOMOVE);
            update();
            if (!SetTimer(hwnd, 1, 80, nullptr) || !SetTimer(hwnd, 2, 2500, nullptr))
                return -1;
            return 0;
        case WM_DPICHANGED: {
            dpi = LOWORD(wp);
            auto r = reinterpret_cast<RECT *>(lp);
            layout(r->left, r->top, 0);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            RECT area{};
            GetClientRect(hwnd, &area);
            paint(dc, area, [&](auto &g) { view::panel(g, status, feedback, task.valid()); });
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DRAWITEM: {
            auto item = reinterpret_cast<DRAWITEMSTRUCT *>(lp);
            for (auto &c : view::controls)
                if (c.id == int(item->CtlID))
                    paint(item->hDC, item->rcItem,
                          [&](auto &g) { view::button(g, c, item->itemState, hot == item->hwndItem); });
            return TRUE;
        }
        case WM_TIMER:
            if (wp == 1)
                tick();
            else if (!task.valid())
                update();
            return 0;
        case WM_COMMAND:
            if (HIWORD(wp) == BN_CLICKED && lp && GetDlgItem(hwnd, LOWORD(wp)) == HWND(lp) &&
                IsWindowEnabled(HWND(lp)))
                command(LOWORD(wp));
            return 0;
        case WM_CLOSE:
            if (task.valid())
                MessageBeep(MB_ICONWARNING);
            else
                DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        auto self = reinterpret_cast<Window *>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<Window *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
            self->hwnd = h;
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
        }
        return self ? self->handle(msg, wp, lp) : DefWindowProcW(h, msg, wp, lp);
    }

  public:
    int run(HINSTANCE instance) {
        shell::Handle guard(CreateMutexW(nullptr, FALSE, L"Local\\RobustExplorerRestarterTool"), CloseHandle);
        if (!guard)
            return 1;
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            if (HWND other = FindWindowW(windowClass, nullptr)) {
                ShowWindowAsync(other, SW_RESTORE);
                SetForegroundWindow(other);
            }
            return 0;
        }
        WNDCLASSW wc{};
        wc.lpfnWndProc = proc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = windowClass;
        if (!RegisterClassW(&wc) ||
            !CreateWindowW(windowClass, title, style, CW_USEDEFAULT, CW_USEDEFAULT, view::width, view::height,
                           nullptr, nullptr, instance, this)) {
            MessageBoxW(nullptr, L"无法创建窗口", title, MB_ICONERROR);
            return 1;
        }
        ShowWindow(hwnd, SW_SHOW);
        SetFocus(hwnd);
        MSG msg{};
        BOOL rc;
        while ((rc = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB) {
                SetFocus(GetNextDlgTabItem(hwnd, GetFocus() == hwnd ? nullptr : GetFocus(),
                                           GetKeyState(VK_SHIFT) < 0));
            } else if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && IsChild(hwnd, msg.hwnd)) {
                SendMessageW(msg.hwnd, BM_CLICK, 0, 0);
            } else {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        return rc < 0 ? 1 : 0;
    }
};

shell::Result cli(int argc, wchar_t **argv) {
    if (argc != 2)
        return {2, L"请只指定一个参数，使用 /help 查看帮助"};
    std::wstring cmd = argv[1];
    if (cmd == L"/restart" || cmd == L"-r")
        return shell::execute(Action::Restart);
    if (cmd == L"/kill" || cmd == L"-k")
        return shell::execute(Action::Stop);
    if (cmd == L"/start" || cmd == L"-s")
        return shell::execute(Action::Start);
    if (cmd == L"/status" || cmd == L"-st") {
        auto status = shell::inspect();
        if (status.state == shell::State::Unknown)
            return shell::failure(L"无法查询桌面外壳", status.error);
        if (status.state == shell::State::Stopped)
            return {1, L"Explorer 桌面外壳未运行"};
        return {0, L"Explorer 桌面外壳正在运行，PID " + std::to_wstring(status.pid)};
    }
    if (cmd == L"/help" || cmd == L"-h" || cmd == L"/?")
        return {0, L"Explorer 重启工具（无参数打开界面）\r\n"
                   L"/status  -st  查询当前桌面外壳\r\n/start   -s   启动桌面外壳\r\n"
                   L"/restart -r   强制终止并恢复桌面外壳\r\n/kill    -k   强制终止桌面外壳\r\n"
                   L"/help    -h   显示帮助\r\n注意：终止和重启不询问确认，可能中断文件操作。"};
    return {2, L"未知参数，请使用 /help 查看帮助"};
}

int output(shell::Result result) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE) {
        AttachConsole(ATTACH_PARENT_PROCESS);
        out = GetStdHandle(STD_OUTPUT_HANDLE);
    }
    result.message += L"\r\n";
    DWORD mode, written;
    auto data = result.message.c_str();
    int n = int(result.message.size());
    if (GetConsoleMode(out, &mode))
        WriteConsoleW(out, data, n, &written, nullptr);
    else {
        int bytes = WideCharToMultiByte(CP_UTF8, 0, data, n, nullptr, 0, nullptr, nullptr);
        if (bytes <= 0)
            return 1;
        std::vector<char> utf8(bytes);
        if (WideCharToMultiByte(CP_UTF8, 0, data, n, utf8.data(), bytes, nullptr, nullptr) != bytes)
            return 1;
        WriteFile(out, utf8.data(), bytes, &written, nullptr);
    }
    return result.code;
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc = 0;
    std::unique_ptr<wchar_t *, decltype(&LocalFree)> args(CommandLineToArgvW(GetCommandLineW(), &argc),
                                                          LocalFree);
    if (!args)
        return 1;
    if (argc > 1) {
        try {
            return output(cli(argc, args.get()));
        } catch (...) {
            return output({1, L"操作异常，请检查桌面状态"});
        }
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
        return 1;
    int result = Window().run(instance);
    Gdiplus::GdiplusShutdown(token);
    return result;
}
