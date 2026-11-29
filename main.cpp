#include "raylib.h"
#include "rlgl.h"
#include <math.h>
#include "windowSettings.h"
#include "bridge.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#define CloseWindow Win32CloseWindow
#define ShowCursor Win32ShowCursor
#define Rectangle Win32Rectangle
#define DrawText Win32DrawText
#define DrawTextEx Win32DrawTextEx
#define LoadImage Win32LoadImage
#define PlaySound Win32PlaySound
#include <windows.h>
#include <dwmapi.h>
#undef CloseWindow
#undef ShowCursor
#undef Rectangle
#undef DrawText
#undef DrawTextEx
#undef LoadImage
#undef PlaySound
#include <GLFW/glfw3.h>
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_ROUND
#define DWMWCP_DONOTROUND 1
#define DWMWCP_ROUND 2
#endif
#ifndef DWMWA_EXTENDED_FRAME_BOUNDS
#define DWMWA_EXTENDED_FRAME_BOUNDS 9
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif
#ifndef DWMWA_COLOR_NONE
#define DWMWA_COLOR_NONE 0xFFFFFFFEu
#endif
#ifndef DWMWA_TRANSITIONS_FORCEDISABLED
#define DWMWA_TRANSITIONS_FORCEDISABLED 3
#endif
#endif

#if defined(_WIN32)
#define SCREN_CUSTOM_CHROME 1
#else
#define SCREN_CUSTOM_CHROME 0
#endif

struct ScrEnState {
    bool keepRunning;
    float dpiScale, borderThickness, titleHeight;
    bool closePressed, maxPressed, minPressed;
    Vector2 rawMouse;
    Camera2D canvasCam;
    bool inWorld;
    bool originResize;
    int resizeEdge;
    Vector2 dragStartMouse;
    Rectangle dragStartRect;
    float closeHover, maxHover, minHover;
} state = {
    true,
    1.0f, 12.0f, 0.0f,
    false, false, false,
    { 0, 0 },
    { 0 },
    false,
    false, 0, { 0, 0 }, { 0, 0, 0, 0 },
    0.0f, 0.0f, 0.0f
};

static void ClientSize(int* w, int* h) {
    *w = GetScreenWidth();
    *h = GetScreenHeight();
#if SCREN_CUSTOM_CHROME
    HWND hwnd = (HWND)GetWindowHandle();
    RECT cr{};
    if (hwnd && GetClientRect(hwnd, &cr) && cr.right > 0 && cr.bottom > 0) {
        *w = cr.right;
        *h = cr.bottom;
    }
#endif
}

int GetContentWidth() {
    int w, h;
    ClientSize(&w, &h);
    return (w > 1) ? w : 1;
}

int GetContentHeight() {
    int w, h;
    ClientSize(&w, &h);
#if SCREN_CUSTOM_CHROME
    h -= (int)state.titleHeight;
    return (h > 0) ? h : 1;
#else
    return h;
#endif
}

Rectangle GetContentRect() {
    return { 0, 0, (float)GetContentWidth(), (float)GetContentHeight() };
}

float GetWorldScale() {
    float vh = (float)config.virtualHeight;
    if (vh < 1.0f) vh = 1080.0f;
    float ch = (float)GetContentHeight();
    if (ch < 1.0f) return 1.0f;
    return ch / vh;
}

float GetWorldHeight() {
    float vh = (float)config.virtualHeight;
    return (vh < 1.0f) ? 1080.0f : vh;
}

float GetWorldWidth() {
    return (float)GetContentWidth() / GetWorldScale();
}

Vector2 GetContentMouse() {
    float s = GetWorldScale();
    return { state.rawMouse.x / s, (state.rawMouse.y - state.titleHeight) / s };
}

Vector2 Align(float nx, float ny, Vector2 pad) {
    return { nx * GetWorldWidth() + pad.x, ny * GetWorldHeight() + pad.y };
}

static Camera2D MakeCanvasCamera() {
    Camera2D cam = { 0 };
    cam.zoom = GetWorldScale();
    cam.target = { 0.0f, 0.0f };
    cam.offset = { 0.0f, state.titleHeight };
    return cam;
}

static void ApplyCanvasMouse() {
    float s = GetWorldScale();
    if (s < 0.0001f) s = 1.0f;
    SetMouseOffset(0, -(int)state.titleHeight);
    SetMouseScale(1.0f / s, 1.0f / s);
}

static void ClearCanvasMouse() {
    SetMouseOffset(0, 0);
    SetMouseScale(1.0f, 1.0f);
}

void BeginWorld(Vector2 target, float zoom) {
    if (zoom < 0.0001f) zoom = 1.0f;
    float s = GetWorldScale();
    Camera2D cam = { 0 };
    cam.zoom = s * zoom;
    cam.target = target;
    cam.offset = {
        (float)GetContentWidth() * 0.5f,
        state.titleHeight + (float)GetContentHeight() * 0.5f
    };
    BeginMode2D(cam);
    state.inWorld = true;
}

void EndWorld() {
    if (!state.inWorld) return;
    EndMode2D();
    BeginMode2D(state.canvasCam);
    state.inWorld = false;
}

#if SCREN_CUSTOM_CHROME
static WNDPROC s_glfwWndProc = nullptr;
static bool s_inFrame = false;
static bool s_sizing = false;
static bool s_committing = false;

static LRESULT HitTest(HWND hwnd, LPARAM lParam) {
    POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
    RECT wr{};
    GetWindowRect(hwnd, &wr);
    int x = pt.x - wr.left;
    int y = pt.y - wr.top;
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    int b = (int)state.borderThickness;
    if (b < 8) b = 8;

    if (!IsZoomed(hwnd)) {
        bool top = y < b, bottom = y >= h - b, left = x < b, right = x >= w - b;
        if (top || bottom || left || right) return HTCLIENT;
    }

    float btnW = 46.0f * (state.dpiScale < 0.5f ? 1.0f : state.dpiScale);
    if (y >= 0 && y < (int)state.titleHeight && x >= w - (int)(btnW * 3.0f)) return HTCLIENT;
    if (y >= 0 && y < (int)state.titleHeight) return HTCAPTION;
    return HTCLIENT;
}

static void PaintFrame();

static bool RectLooksDocked(const RECT& wr, const RECT& zone) {
    int slop = (int)(32.0f * (state.dpiScale < 0.5f ? 1.0f : state.dpiScale));
    if (slop < 32) slop = 32;
    auto close = [&](long a, long b) { long d = a - b; return d <= slop && d >= -slop; };
    long ww = wr.right - wr.left;
    long wh = wr.bottom - wr.top;
    long zw = zone.right - zone.left;
    long zh = zone.bottom - zone.top;
    if (zw < 1 || zh < 1) return false;
    bool flushL = close(wr.left, zone.left);
    bool flushR = close(wr.right, zone.right);
    bool flushT = close(wr.top, zone.top);
    bool flushB = close(wr.bottom, zone.bottom);
    bool tall = (wh + slop >= zh) || (wh * 10 >= zh * 9);
    bool wide = (ww + slop >= zw) || (ww * 10 >= zw * 9);
    bool halfW = ww * 2 + slop * 2 >= zw && ww * 2 <= zw + slop * 4;
    if (tall && (flushL || flushR)) return true;
    if (tall && halfW) return true;
    if (wide && (flushT || flushB)) return true;
    int edges = (int)flushL + (int)flushR + (int)flushT + (int)flushB;
    bool chunk = (ww * 3 >= zw - slop) && (wh * 3 >= zh - slop);
    return edges >= 2 && chunk;
}

static bool WindowIsSnappedOrMaxed(HWND hwnd) {
    if (!hwnd) return false;
    if (IsZoomed(hwnd)) return true;

    using ArrangedFn = BOOL (__stdcall *)(HWND);
    static ArrangedFn arranged = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        arranged = (ArrangedFn)GetProcAddress(GetModuleHandleA("user32.dll"), "IsWindowArranged");
    }
    if (arranged && arranged(hwnd)) return true;

    RECT wr{};
    if (!GetWindowRect(hwnd, &wr)) return false;
    RECT vis = wr;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &vis, sizeof(vis))))
        wr = vis;

    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfo(mon, &mi)) return false;
    if (RectLooksDocked(wr, mi.rcWork)) return true;
    if (RectLooksDocked(wr, mi.rcMonitor)) return true;
    return false;
}

static float ChromeRadius(int w, int h) {
    HWND hwnd = (HWND)GetWindowHandle();
    if (!state.originResize && hwnd && WindowIsSnappedOrMaxed(hwnd)) return 0.0f;
    float r = 8.0f * (state.dpiScale < 0.5f ? 1.0f : state.dpiScale);
    float cap = fminf((float)w, (float)h) * 0.5f;
    return (r > cap) ? cap : r;
}

#ifndef RL_FUNC_ADD
#define RL_FUNC_ADD 0x8006
#endif

static DWORD s_cornerPref = 0xFFFFFFFFu;
static void UpdateCornerPref(HWND hwnd) {
    if (!hwnd) return;
    if (s_committing || state.originResize) return;
    DWORD pref = WindowIsSnappedOrMaxed(hwnd) ? DWMWCP_DONOTROUND : DWMWCP_ROUND;
    if (pref == s_cornerPref) return;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof(pref));
    s_cornerPref = pref;
    MARGINS margins = { 1, 1, 1, 1 };
    DwmExtendFrameIntoClientArea(hwnd, &margins);
}

// Draw + swap NOW. No glfwPollEvents, no vsync wait. That's the lag.
static void PresentNow() {
    if (s_inFrame) return;
    s_inFrame = true;
    PaintFrame();
    rlDrawRenderBatchActive();
    GLFWwindow* gw = glfwGetCurrentContext();
    if (gw) glfwSwapBuffers(gw);
    s_inFrame = false;
}

// User idea: when the origin moves (left/up), paint the new contents first
// with the top-left still planted, THEN slide the HWND into place.
static void CommitOriginRect(int x, int y, int w, int h) {
    HWND hwnd = (HWND)GetWindowHandle();
    if (!hwnd) return;
    RECT cur{};
    GetWindowRect(hwnd, &cur);
    int cx = cur.left, cy = cur.top;
    int cw = cur.right - cur.left, ch = cur.bottom - cur.top;
    if (x == cx && y == cy && w == cw && h == ch) return;
    if (w < config.minWidth) w = config.minWidth;
    if (h < config.minHeight) h = config.minHeight;

    int gw = (w > cw) ? w : cw;
    int gh = (h > ch) ? h : ch;
    const UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;

    s_committing = true;
    if (gw != cw || gh != ch) {
        SetWindowPos(hwnd, nullptr, cx, cy, gw, gh, flags | SWP_NOMOVE);
        if (s_glfwWndProc) {
            CallWindowProc(s_glfwWndProc, hwnd, WM_SIZE, SIZE_RESTORED,
                           (LPARAM)((gh << 16) | (gw & 0xFFFF)));
        }
    }

    PresentNow();

    SetWindowPos(hwnd, nullptr, x, y, w, h, flags);
    if (w != gw || h != gh) {
        if (s_glfwWndProc) {
            CallWindowProc(s_glfwWndProc, hwnd, WM_SIZE, SIZE_RESTORED,
                           (LPARAM)((h << 16) | (w & 0xFFFF)));
        }
    }
    s_committing = false;
}

static Vector2 ClientMouse(HWND hwnd) {
    POINT p{};
    GetCursorPos(&p);
    if (hwnd) ScreenToClient(hwnd, &p);
    return { (float)p.x, (float)p.y };
}

static void ApplyHoverCursor(bool edgeT, bool edgeB, bool edgeL, bool edgeR, bool dragging) {
    LPCSTR id = IDC_ARROW;
    if (dragging) {
        int e = state.resizeEdge;
        bool t = e & 1, btm = e & 2, l = e & 4, r = e & 8;
        if ((t && l) || (btm && r)) id = IDC_SIZENWSE;
        else if ((t && r) || (btm && l)) id = IDC_SIZENESW;
        else if (t || btm) id = IDC_SIZENS;
        else id = IDC_SIZEWE;
    } else if (edgeT || edgeB || edgeL || edgeR) {
        if ((edgeT && edgeL) || (edgeB && edgeR)) id = IDC_SIZENWSE;
        else if ((edgeT && edgeR) || (edgeB && edgeL)) id = IDC_SIZENESW;
        else if (edgeT || edgeB) id = IDC_SIZENS;
        else id = IDC_SIZEWE;
    }
    SetCursor(LoadCursor(nullptr, id));
    if (id == IDC_ARROW) SetMouseCursor(MOUSE_CURSOR_DEFAULT);
    else if (id == IDC_SIZENS) SetMouseCursor(MOUSE_CURSOR_RESIZE_NS);
    else if (id == IDC_SIZEWE) SetMouseCursor(MOUSE_CURSOR_RESIZE_EW);
    else if (id == IDC_SIZENWSE) SetMouseCursor(MOUSE_CURSOR_RESIZE_NWSE);
    else SetMouseCursor(MOUSE_CURSOR_RESIZE_NESW);
}

static void SetDwmTransitions(HWND hwnd, bool enabled);
static void HandleOriginResize(int w, int h) {
    HWND hwnd = (HWND)GetWindowHandle();
    Vector2 local = ClientMouse(hwnd);
    float b = state.borderThickness;
    if (b < 8.0f) b = 8.0f;
    bool edgeT = local.y >= 0.0f && local.y < b;
    bool edgeB = local.y > (float)h - b && local.y <= (float)h;
    bool edgeL = local.x >= 0.0f && local.x < b;
    bool edgeR = local.x > (float)w - b && local.x <= (float)w;
    bool originEdge = edgeT || edgeB || edgeL || edgeR;

    if (IsMouseButtonReleased(MOUSE_LEFT_BUTTON) && state.originResize) {
        state.originResize = false;
        ReleaseCapture();
        glfwSwapInterval(config.vsync ? 1 : 0);
        SetDwmTransitions(hwnd, true);
    }

    if (IsWindowMaximized()) ApplyHoverCursor(false, false, false, false, false);
    else ApplyHoverCursor(edgeT, edgeB, edgeL, edgeR, state.originResize);

    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && originEdge && !IsWindowMaximized()) {
        RECT wr{};
        if (hwnd) GetWindowRect(hwnd, &wr);
        POINT p{};
        GetCursorPos(&p);
        state.originResize = true;
        state.resizeEdge = (edgeT ? 1 : 0) | (edgeB ? 2 : 0) | (edgeL ? 4 : 0) | (edgeR ? 8 : 0);
        state.dragStartMouse = { (float)p.x, (float)p.y };
        state.dragStartRect = { (float)wr.left, (float)wr.top, (float)(wr.right - wr.left), (float)(wr.bottom - wr.top) };
        if (hwnd) SetCapture(hwnd);
        glfwSwapInterval(0);
        SetDwmTransitions(hwnd, false);
    }

    if (state.originResize) {
        POINT p{};
        GetCursorPos(&p);
        float dx = (float)p.x - state.dragStartMouse.x;
        float dy = (float)p.y - state.dragStartMouse.y;
        float L = state.dragStartRect.x;
        float T = state.dragStartRect.y;
        float R = L + state.dragStartRect.width;
        float B = T + state.dragStartRect.height;
        if (state.resizeEdge & 8) R += dx;
        if (state.resizeEdge & 2) B += dy;
        if (state.resizeEdge & 4) L += dx;
        if (state.resizeEdge & 1) T += dy;
        if (R - L < (float)config.minWidth) {
            if (state.resizeEdge & 4) L = R - (float)config.minWidth;
            else R = L + (float)config.minWidth;
        }
        if (B - T < (float)config.minHeight) {
            if (state.resizeEdge & 1) T = B - (float)config.minHeight;
            else B = T + (float)config.minHeight;
        }
        CommitOriginRect((int)L, (int)T, (int)(R - L), (int)(B - T));
    }
}

static LRESULT CALLBACK ScrEnWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_NCCALCSIZE:
        if (wParam) {
            NCCALCSIZE_PARAMS* p = (NCCALCSIZE_PARAMS*)lParam;
            if (IsZoomed(hwnd)) {
                HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfo(mon, &mi)) p->rgrc[0] = mi.rcWork;
            }
            return 0;
        }
        break;
    case WM_NCHITTEST:
        return HitTest(hwnd, lParam);
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            int w, h;
            ClientSize(&w, &h);
            Vector2 local = ClientMouse(hwnd);
            float b = state.borderThickness;
            if (b < 8.0f) b = 8.0f;
            bool edgeT = !IsZoomed(hwnd) && local.y >= 0.0f && local.y < b;
            bool edgeB = !IsZoomed(hwnd) && local.y > (float)h - b && local.y <= (float)h;
            bool edgeL = !IsZoomed(hwnd) && local.x >= 0.0f && local.x < b;
            bool edgeR = !IsZoomed(hwnd) && local.x > (float)w - b && local.x <= (float)w;
            ApplyHoverCursor(edgeT, edgeB, edgeL, edgeR, state.originResize);
            return TRUE;
        }
        break;
    case WM_CAPTURECHANGED:
        if ((HWND)lParam != hwnd) state.originResize = false;
        break;
    case WM_NCACTIVATE:
        return TRUE;
    case WM_ERASEBKGND:
        return 1;
    case WM_ENTERSIZEMOVE:
        s_sizing = true;
        glfwSwapInterval(0);
        SetDwmTransitions(hwnd, false);
        break;
    case WM_EXITSIZEMOVE:
        s_sizing = false;
        glfwSwapInterval(config.vsync ? 1 : 0);
        SetDwmTransitions(hwnd, true);
        s_cornerPref = 0xFFFFFFFFu;
        UpdateCornerPref(hwnd);
        PresentNow();
        break;
    case WM_SIZE: {
        LRESULT r = s_glfwWndProc
            ? CallWindowProc(s_glfwWndProc, hwnd, msg, wParam, lParam)
            : DefWindowProc(hwnd, msg, wParam, lParam);
        if (wParam != SIZE_MINIMIZED && !s_committing) {
            if (wParam == SIZE_MAXIMIZED || wParam == SIZE_RESTORED)
                s_cornerPref = 0xFFFFFFFFu;
            UpdateCornerPref(hwnd);
            PresentNow();
        }
        return r;
    }
    case WM_WINDOWPOSCHANGED:
        if (!s_committing) UpdateCornerPref(hwnd);
        break;
    case WM_PAINT:
        if (s_sizing) {
            PresentNow();
            ValidateRect(hwnd, nullptr);
            return 0;
        }
        break;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mmi = (MINMAXINFO*)lParam;
        if (s_glfwWndProc) CallWindowProc(s_glfwWndProc, hwnd, msg, wParam, lParam);
        mmi->ptMinTrackSize.x = config.minWidth;
        mmi->ptMinTrackSize.y = config.minHeight;
        return 0;
    }
    default:
        break;
    }
    if (s_glfwWndProc) return CallWindowProc(s_glfwWndProc, hwnd, msg, wParam, lParam);
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

static void SetupCustomChrome() {
    HWND hwnd = (HWND)GetWindowHandle();
    if (!hwnd) return;
    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    style &= ~(LONG_PTR)WS_POPUP;
    style |= WS_OVERLAPPEDWINDOW;
    SetWindowLongPtr(hwnd, GWL_STYLE, style);
    s_glfwWndProc = (WNDPROC)SetWindowLongPtr(hwnd, GWLP_WNDPROC, (LONG_PTR)ScrEnWndProc);

    SetWindowRgn(hwnd, nullptr, TRUE);
    DWORD corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
    s_cornerPref = corner;
    COLORREF noBorder = (COLORREF)DWMWA_COLOR_NONE;
    DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &noBorder, sizeof(noBorder));
    BOOL disable = FALSE;
    DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &disable, sizeof(disable));
    MARGINS margins = { 1, 1, 1, 1 };
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void SetDwmTransitions(HWND hwnd, bool enabled) {
    if (!hwnd) return;
    BOOL disable = enabled ? FALSE : TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &disable, sizeof(disable));
}

static float Approach01(float cur, float target, float dt) {
    float k = 14.0f;
    float n = cur + (target - cur) * fminf(1.0f, dt * k);
    if (fabsf(n - target) < 0.004f) return target;
    return n;
}

static Color MixColor(Color a, Color b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    return {
        (unsigned char)(a.r + (b.r - a.r) * t),
        (unsigned char)(a.g + (b.g - a.g) * t),
        (unsigned char)(a.b + (b.b - a.b) * t),
        (unsigned char)(a.a + (b.a - a.a) * t)
    };
}

static void TeardownCustomChrome() {
    HWND hwnd = (HWND)GetWindowHandle();
    if (hwnd && s_glfwWndProc) {
        SetWindowLongPtr(hwnd, GWLP_WNDPROC, (LONG_PTR)s_glfwWndProc);
        s_glfwWndProc = nullptr;
    }
}

static void HandleWindowControls(Vector2 mouse, int w) {
    HWND hwnd = (HWND)GetWindowHandle();
    Vector2 local = ClientMouse(hwnd);
    POINT screen{};
    GetCursorPos(&screen);
    HWND under = WindowFromPoint(screen);
    bool onUs = hwnd && (under == hwnd || IsChild(hwnd, under));
    bool inside = local.x >= 0.0f && local.y >= 0.0f && local.x < (float)w && local.y < state.titleHeight + 1.0f;
    (void)mouse;

    float btnW = 46.0f * state.dpiScale;
    Rectangle closeBtn = { (float)w - btnW, 0, btnW, state.titleHeight };
    Rectangle maxBtn   = { (float)w - (btnW * 2), 0, btnW, state.titleHeight };
    Rectangle minBtn   = { (float)w - (btnW * 3), 0, btnW, state.titleHeight };
    bool overClose = onUs && inside && CheckCollisionPointRec(local, closeBtn);
    bool overMax   = onUs && inside && CheckCollisionPointRec(local, maxBtn);
    bool overMin   = onUs && inside && CheckCollisionPointRec(local, minBtn);
    float dt = GetFrameTime();
    if (dt > 0.05f) dt = 0.05f;
    state.closeHover = Approach01(state.closeHover, overClose ? 1.0f : 0.0f, dt);
    state.maxHover   = Approach01(state.maxHover,   overMax   ? 1.0f : 0.0f, dt);
    state.minHover   = Approach01(state.minHover,   overMin   ? 1.0f : 0.0f, dt);
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
        if (overClose) state.closePressed = true;
        else if (overMax) state.maxPressed = true;
        else if (overMin) state.minPressed = true;
    }
    if (IsMouseButtonReleased(MOUSE_LEFT_BUTTON)) {
        if (state.closePressed && overClose) state.keepRunning = false;
        else if (state.minPressed && overMin) {
            SetDwmTransitions(hwnd, true);
            MinimizeWindow();
        }
        else if (state.maxPressed && overMax) {
            SetDwmTransitions(hwnd, true);
            if (IsWindowMaximized()) RestoreWindow();
            else MaximizeWindow();
            s_cornerPref = 0xFFFFFFFFu;
            UpdateCornerPref(hwnd);
        }
        state.closePressed = state.maxPressed = state.minPressed = false;
    }
}

static void DrawTitleBar(int w, Vector2 m, float s) {
    DrawRectangle(0, (int)state.titleHeight - 1, w, 1, Fade(RAYWHITE, 0.06f));
    int fontSize = (int)(20 * s);
    int textWidth = MeasureText(config.windowTitle, fontSize);
    float btnW = 46.0f * s;
    float sepX = (w - (btnW * 3)) - (8 * s);
    float idealX = (w / 2.0f) - (textWidth / 2.0f);
    float maxX = sepX - (12 * s) - textWidth;
    float textX = (idealX < maxX) ? idealX : maxX;
    if (textX < 8 * s) textX = 8 * s;
    DrawText(config.windowTitle, (int)textX, (int)(10 * s), fontSize, config.titleTextColor);
    DrawLineEx({sepX, 12 * s}, {sepX, state.titleHeight - 12 * s}, 1.0f, Fade(config.titleTextColor, 0.2f));
    Rectangle closeR = { (float)w - btnW, 0, btnW, state.titleHeight };
    Rectangle maxR   = { (float)w - (btnW * 2), 0, btnW, state.titleHeight };
    Rectangle minR   = { (float)w - (btnW * 3), 0, btnW, state.titleHeight };
    if (state.closeHover > 0.001f)
        DrawRectangleRec(closeR, Fade(config.closeHoverColor, state.closeHover * (state.closePressed ? 0.92f : 0.55f)));
    if (state.maxHover > 0.001f)
        DrawRectangleRec(maxR, Fade(config.maxHoverColor, state.maxHover * (state.maxPressed ? 0.7f : 0.32f)));
    if (state.minHover > 0.001f)
        DrawRectangleRec(minR, Fade(config.minHoverColor, state.minHover * (state.minPressed ? 0.7f : 0.32f)));
    float iS = roundf(5.0f * s);
    float cx = roundf(closeR.x + btnW / 2);
    float cy = roundf(state.titleHeight / 2);
    Color closeIcon = MixColor(config.iconColor, WHITE, state.closeHover);
    DrawLineEx({cx - iS, cy - iS}, {cx + iS, cy + iS}, 1.3f, closeIcon);
    DrawLineEx({cx + iS, cy - iS}, {cx - iS, cy + iS}, 1.3f, closeIcon);
    cx = roundf(maxR.x + btnW / 2);
    if (!IsWindowMaximized()) {
        DrawRectangleLinesEx({cx - iS, cy - iS, iS * 2, iS * 2}, 1.3f, config.iconColor);
    } else {
        DrawRectangleLinesEx({cx - iS + 2 * s, cy - iS - 2 * s, iS * 2, iS * 2}, 1.3f, config.iconColor);
        DrawRectangleRec({cx - iS - s, cy - iS + s, iS * 2, iS * 2}, config.titleBarColor);
        DrawRectangleLinesEx({cx - iS - s, cy - iS + s, iS * 2, iS * 2}, 1.3f, config.iconColor);
    }
    cx = roundf(minR.x + btnW / 2);
    DrawLineEx({cx - iS, cy}, {cx + iS, cy}, 1.3f, config.iconColor);
}
#endif

static void PaintFrame() {
    int w, h;
    ClientSize(&w, &h);
#if SCREN_CUSTOM_CHROME
    rlViewport(0, 0, w, h);
#endif
    BeginDrawing();
#if SCREN_CUSTOM_CHROME
    int title = (int)state.titleHeight;
    ClearBackground(config.backgroundColor);
    DrawRectangle(0, 0, w, title, config.titleBarColor);
#else
    ClearBackground(config.backgroundColor);
#endif
    state.rawMouse = GetMousePosition();
    state.canvasCam = MakeCanvasCamera();
    state.inWorld = false;
#if SCREN_CUSTOM_CHROME
    int sx = 0;
    int sy = title;
    int sw = w;
    int sh = h - title;
    if (sh < 1) sh = 1;
    BeginScissorMode(sx, sy, sw, sh);
#endif
    BeginMode2D(state.canvasCam);
    ApplyCanvasMouse();
    UserDraw();
    if (state.inWorld) {
        EndMode2D();
        state.inWorld = false;
    }
    EndMode2D();
    ClearCanvasMouse();
#if SCREN_CUSTOM_CHROME
    EndScissorMode();
    DrawTitleBar(w, state.rawMouse, state.dpiScale);
#endif
}

void UpdateEngine() {
    int w, h;
    ClientSize(&w, &h);
    state.rawMouse = GetMousePosition();
    state.dpiScale = GetWindowScaleDPI().x;
    if (state.dpiScale < 0.5f) state.dpiScale = 1.0f;
#if SCREN_CUSTOM_CHROME
    state.titleHeight = 40.0f * state.dpiScale;
    state.borderThickness = 8.0f * state.dpiScale;
    HandleOriginResize(w, h);
    if (!state.originResize) HandleWindowControls(state.rawMouse, w);
    UpdateCornerPref((HWND)GetWindowHandle());
#else
    state.titleHeight = 0.0f;
    state.borderThickness = 0.0f;
#endif
    ApplyCanvasMouse();
    UserUpdate();
    ClearCanvasMouse();
}

void DrawEngine() {
#if SCREN_CUSTOM_CHROME
    if (s_inFrame) return;
#endif
    PaintFrame();
    EndDrawing();
}

int main() {
    unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT;
    if (config.vsync) flags |= FLAG_VSYNC_HINT;
#if SCREN_CUSTOM_CHROME
    flags |= FLAG_WINDOW_UNDECORATED;
#endif
    SetConfigFlags(flags);

    InitWindow(config.windowWidth, config.windowHeight, config.windowTitle);
#if SCREN_CUSTOM_CHROME
    SetupCustomChrome();
#endif
    SetWindowMinSize(config.minWidth, config.minHeight);
    SetExitKey(config.exitKey);
    if (config.targetFPS > 0) SetTargetFPS(config.targetFPS);

    state.dpiScale = GetWindowScaleDPI().x;
    if (state.dpiScale < 0.5f) state.dpiScale = 1.0f;
#if SCREN_CUSTOM_CHROME
    state.titleHeight = 40.0f * state.dpiScale;
#endif

    if (config.iconPath && config.iconPath[0] && FileExists(config.iconPath)) {
        Image icon = LoadImage(config.iconPath);
        SetWindowIcon(icon);
        UnloadImage(icon);
    }

    UserInit();

    while (state.keepRunning && !WindowShouldClose()) {
        UpdateEngine();
        DrawEngine();
    }

    UserShutdown();
#if SCREN_CUSTOM_CHROME
    TeardownCustomChrome();
#endif
    CloseWindow();
    return 0;
}
