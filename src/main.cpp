#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <shellapi.h>

static HWND panel;
static NOTIFYICONDATAW tray;
static UINT explorer;
static constexpr UINT TrayEvent = WM_APP + 1;
#if STAGE >= 1
static constexpr UINT MediaEvent = WM_APP + 2;
#endif
static constexpr UINT ExitEvent = WM_APP + 3;
static constexpr int ExitItem = 1;
static constexpr int panelWidth=338, panelHeight=142;

static void registerIcon() {
    tray.cbSize = sizeof(tray);
    tray.hWnd = panel;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray.uCallbackMessage = TrayEvent;
    if (!tray.hIcon) tray.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
    lstrcpyW(tray.szTip, L"Медиапульт");
    if (Shell_NotifyIconW(NIM_ADD, &tray)) KillTimer(panel, 3);
    else SetTimer(panel, 3, 3000, nullptr);
}

static void trayMenu() {
    POINT pt;
    GetCursorPos(&pt);
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, ExitItem, L"Выход");
    SetForegroundWindow(panel);
    int choice = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD,
                                pt.x, pt.y, 0, panel, nullptr);
    DestroyMenu(menu);
    PostMessageW(panel, WM_NULL, 0, 0);
    if (choice == ExitItem) PostMessageW(panel,ExitEvent,0,0);
}

#if STAGE >= 1
#include "media.h"
#endif
#if STAGE >= 2
#include "panel.h"
#endif

static LRESULT CALLBACK windowProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
#if STAGE >= 3
    if (msg==WM_GETOBJECT && panel) return accessibleWindow(w,wp,lp);
    if (settingsMessage(w,msg,wp,lp)) return 0;
#endif
    if (explorer && msg == explorer) {registerIcon(); return 0;}
    switch (msg) {
#ifdef FIXTURE
    case WM_APP+10:
        AcquireSRWLockExclusive(&media::lock);
        media::request={None,media::generation,Tick(wp)};
        ReleaseSRWLockExclusive(&media::lock);
        SetEvent(media::wake);
        return 0;
#endif
    case ExitEvent: DestroyWindow(w); return 0;
    case WM_CLOSE: return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xfff0) == SC_CLOSE || (wp & 0xfff0) == SC_MINIMIZE) return 0;
        break;
    case TrayEvent:
        if (lp == WM_RBUTTONUP) trayMenu();
        if (lp == WM_LBUTTONUP) SetForegroundWindow(w);
        return 0;
    case WM_TIMER:
        if (wp == 3) {registerIcon(); return 0;}
#ifdef PROBE
        if (wp == 9) {DestroyWindow(w); return 0;}
#endif
        break;
    case WM_DESTROY:
#if STAGE >= 2
        panelSurface.release();
#endif
        Shell_NotifyIconW(NIM_DELETE, &tray);
        PostQuitMessage(0);
        return 0;
    }
#if STAGE >= 2
    LRESULT result;
    if (handlePanel(w,msg,wp,lp,result)) return result;
#endif
    return DefWindowProcW(w,msg,wp,lp);
}

extern "C" void start() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW cls = {};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpfnWndProc = windowProc;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
#if defined(FIXTURE)
    cls.lpszClassName = L"MediaPanel.Fixture";
#elif defined(INTEGRATION)
    cls.lpszClassName = L"MediaPanel.Integration";
#elif defined(PROBE)
    cls.lpszClassName = L"MediaPanel.Probe";
#else
    cls.lpszClassName = L"MediaPanel.Native";
    HANDLE single = CreateMutexW(nullptr,FALSE,L"Local\\MediaPanel.Native.Single");
    if (single && GetLastError()==ERROR_ALREADY_EXISTS) {
        HWND existing=FindWindowW(cls.lpszClassName,nullptr);
        if (existing) SetForegroundWindow(existing);
        ExitProcess(0);
    }
#endif
    cls.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    if (!RegisterClassW(&cls)) ExitProcess(1);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    const int dpi = GetDpiForSystem();
    int width = MulDiv(panelWidth,dpi,96), height = MulDiv(panelHeight,dpi,96);
    int x=(work.left+work.right-width)/2, y=(work.top+work.bottom-height)/2;
    DWORD style=WS_EX_TOOLWINDOW;
#if STAGE >= 2
    style|=WS_EX_LAYERED;
#endif
#if STAGE >= 3
    loadSettings();
    if (prefs.top) style|=WS_EX_TOPMOST;
    if (restored) {x=prefs.x; y=prefs.y;}
#endif
    panel = CreateWindowExW(style,cls.lpszClassName,L"Медиапульт",WS_POPUP,
        x,y,
        width,height,nullptr,nullptr,cls.hInstance,nullptr);
    if (!panel) ExitProcess(2);
#if STAGE >= 3
    initSettings();
#endif
    explorer = RegisterWindowMessageW(L"TaskbarCreated");
    registerIcon();
#ifdef PROBE
    SetTimer(panel,9,15000,nullptr);
#endif
#if STAGE >= 1
    beginMedia();
#endif
    ShowWindow(panel,SW_SHOWNOACTIVATE);
#if STAGE >= 2
    InvalidateRect(panel,nullptr,FALSE);
    UpdateWindow(panel);
#endif
#if STAGE >= 3
    sizePanel(GetDpiForWindow(panel));
    applyTop();
#endif
    MSG msg;
#if STAGE >= 3
    for (;;) {
        DWORD count=slideTimer?1:0;
        DWORD result=MsgWaitForMultipleObjectsEx(count,&slideTimer,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        if (result==WAIT_FAILED) {
            if (!count) break;
            finishSlide();
        } else if (count && result==WAIT_OBJECT_0) {
            if (scheduleFrame()) slideFrame();
            else finishSlide();
        }
        if (!PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) continue;
        if (msg.message==WM_QUIT) break;
#else
    while(GetMessageW(&msg,nullptr,0,0)>0) {
#endif
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
#if STAGE >= 1
    endMedia();
#endif
    ExitProcess(0);
}
