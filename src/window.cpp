#include "window.h"

#include <windows.h>

#include <cstdio>

#include "gl46.h"

namespace {

constexpr int WGL_CONTEXT_MAJOR_VERSION_ARB = 0x2091;
constexpr int WGL_CONTEXT_MINOR_VERSION_ARB = 0x2092;
constexpr int WGL_CONTEXT_FLAGS_ARB         = 0x2094;
constexpr int WGL_CONTEXT_PROFILE_MASK_ARB  = 0x9126;
constexpr int WGL_CONTEXT_CORE_PROFILE_BIT_ARB  = 0x0001;
constexpr int WGL_CONTEXT_DEBUG_BIT_ARB         = 0x0001;
constexpr int WGL_CONTEXT_FORWARD_COMPATIBLE_BIT_ARB = 0x0002;

using PFNWGLCREATECONTEXTATTRIBSARB = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
using PFNWGLSWAPINTERVALEXT = BOOL(WINAPI*)(int);

PFNWGLSWAPINTERVALEXT wglSwapIntervalEXT_ = nullptr;

const char* kClassName = "Christmas3DWindowClass";

// Without this, Windows virtualises the window on a scaled display: the client
// area comes back smaller than asked for and the result is upscaled and blurry.
// Resolved at runtime so the binary still starts on older Windows versions.
void makeProcessDpiAware() {
    using PFNSetCtx = BOOL(WINAPI*)(HANDLE);
    if (HMODULE user32 = GetModuleHandleA("user32.dll")) {
        auto setCtx = reinterpret_cast<PFNSetCtx>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        if (setCtx && setCtx(reinterpret_cast<HANDLE>(-4))) return;
    }
    SetProcessDPIAware();
}

}  // namespace

Window::~Window() { destroy(); }

long long __stdcall Window::wndProcThunk(void* hwnd, unsigned msg, unsigned long long wp,
                                         long long lp) {
    HWND h = static_cast<HWND>(hwnd);
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
        SetWindowLongPtrA(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrA(h, GWLP_USERDATA));
    if (self) return self->handleMessage(hwnd, msg, wp, lp);
    return DefWindowProcA(h, msg, static_cast<WPARAM>(wp), static_cast<LPARAM>(lp));
}

long long Window::handleMessage(void* hwnd, unsigned msg, unsigned long long wp, long long lp) {
    HWND h = static_cast<HWND>(hwnd);
    switch (msg) {
        case WM_CLOSE:
        case WM_QUIT:
            shouldClose_ = true;
            return 0;
        case WM_DESTROY:
            shouldClose_ = true;
            PostQuitMessage(0);
            return 0;
        case WM_SIZE: {
            int w = LOWORD(lp), hgt = HIWORD(lp);
            if (w > 0 && hgt > 0 && (w != width_ || hgt != height_)) {
                width_ = w;
                height_ = hgt;
                resized_ = true;
            }
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            unsigned vk = static_cast<unsigned>(wp) & 0xFF;
            bool wasDown = (lp & (1 << 30)) != 0;
            if (!wasDown) input_.pressed[vk] = true;
            input_.down[vk] = true;
            if (vk == VK_F4 && (GetKeyState(VK_MENU) & 0x8000)) shouldClose_ = true;
            // Alt+Enter arrives here as a system key. Handling it in the
            // window procedure keeps the main loop out of it, and returning 0
            // stops the default beep for an unhandled Alt combination.
            if (vk == VK_RETURN && !wasDown && (GetKeyState(VK_MENU) & 0x8000)) {
                toggleFullscreen();
            }
            return 0;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP:
            input_.down[static_cast<unsigned>(wp) & 0xFF] = false;
            return 0;
        case WM_LBUTTONDOWN: input_.leftDown = true;  SetCapture(h); return 0;
        case WM_LBUTTONUP:   input_.leftDown = false; ReleaseCapture(); return 0;
        case WM_RBUTTONDOWN: input_.rightDown = true;  SetCapture(h); return 0;
        case WM_RBUTTONUP:   input_.rightDown = false; ReleaseCapture(); return 0;
        case WM_MOUSEMOVE: {
            float x = static_cast<float>(static_cast<short>(LOWORD(lp)));
            float y = static_cast<float>(static_cast<short>(HIWORD(lp)));
            if (trackingMouse_) {
                input_.mouseDX += x - lastMouseX_;
                input_.mouseDY += y - lastMouseY_;
            }
            trackingMouse_ = true;
            lastMouseX_ = x;
            lastMouseY_ = y;
            input_.mouseX = x;
            input_.mouseY = y;
            return 0;
        }
        case WM_MOUSEWHEEL:
            input_.wheel += static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / 120.0f;
            return 0;
        case WM_ERASEBKGND:
            return 1;  // we paint every pixel ourselves
        default:
            break;
    }
    return DefWindowProcA(h, msg, static_cast<WPARAM>(wp), static_cast<LPARAM>(lp));
}

bool Window::create(const char* title, int width, int height) {
    makeProcessDpiAware();
    HINSTANCE inst = GetModuleHandleA(nullptr);

    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = reinterpret_cast<WNDPROC>(&Window::wndProcThunk);
    wc.hInstance = inst;
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    if (!RegisterClassExA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        std::fprintf(stderr, "RegisterClassEx failed\n");
        return false;
    }

    DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc = {0, 0, width, height};
    AdjustWindowRect(&rc, style, FALSE);

    hwnd_ = CreateWindowExA(0, kClassName, title, style, CW_USEDEFAULT, CW_USEDEFAULT,
                            rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, inst, this);
    if (!hwnd_) {
        std::fprintf(stderr, "CreateWindowEx failed\n");
        return false;
    }
    width_ = width;
    height_ = height;

    hdc_ = GetDC(static_cast<HWND>(hwnd_));

    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    int pf = ChoosePixelFormat(static_cast<HDC>(hdc_), &pfd);
    if (!pf || !SetPixelFormat(static_cast<HDC>(hdc_), pf, &pfd)) {
        MessageBoxA(nullptr, "No suitable OpenGL pixel format found.", "Christmas3D", MB_ICONERROR);
        return false;
    }

    // A legacy context first, purely to reach wglCreateContextAttribsARB.
    HGLRC legacy = wglCreateContext(static_cast<HDC>(hdc_));
    if (!legacy || !wglMakeCurrent(static_cast<HDC>(hdc_), legacy)) {
        MessageBoxA(nullptr, "Could not create a legacy OpenGL context.", "Christmas3D", MB_ICONERROR);
        return false;
    }

    auto createAttribs = reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARB>(
        wglGetProcAddress("wglCreateContextAttribsARB"));
    wglSwapIntervalEXT_ =
        reinterpret_cast<PFNWGLSWAPINTERVALEXT>(wglGetProcAddress("wglSwapIntervalEXT"));

    if (createAttribs) {
        int flags = WGL_CONTEXT_FORWARD_COMPATIBLE_BIT_ARB;
#ifndef NDEBUG
        flags |= WGL_CONTEXT_DEBUG_BIT_ARB;
#endif
        const int attribs[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, 4,
                               WGL_CONTEXT_MINOR_VERSION_ARB, 6,
                               WGL_CONTEXT_PROFILE_MASK_ARB,  WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
                               WGL_CONTEXT_FLAGS_ARB,         flags,
                               0};
        HGLRC core = createAttribs(static_cast<HDC>(hdc_), nullptr, attribs);
        if (core) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(legacy);
            hglrc_ = core;
            wglMakeCurrent(static_cast<HDC>(hdc_), core);
        } else {
            std::fprintf(stderr, "[GL] 4.6 core context unavailable, staying on the legacy one\n");
            hglrc_ = legacy;
        }
    } else {
        hglrc_ = legacy;
    }

    if (gl::loadFunctions() > 0) {
        MessageBoxA(nullptr,
                    "This GPU/driver does not expose the required OpenGL 4.6 entry points.\n"
                    "Please update your graphics driver.",
                    "Christmas3D", MB_ICONERROR);
        return false;
    }

    const char* ver = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const char* ren = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    std::printf("OpenGL %s\nGPU     %s\nGLSL    %s\n", ver ? ver : "?", ren ? ren : "?",
                reinterpret_cast<const char*>(glGetString(GL_SHADING_LANGUAGE_VERSION)));

    ShowWindow(static_cast<HWND>(hwnd_), SW_SHOW);
    SetForegroundWindow(static_cast<HWND>(hwnd_));
    resized_ = true;
    return true;
}

void Window::destroy() {
    if (hglrc_) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(static_cast<HGLRC>(hglrc_));
        hglrc_ = nullptr;
    }
    if (hdc_ && hwnd_) {
        ReleaseDC(static_cast<HWND>(hwnd_), static_cast<HDC>(hdc_));
        hdc_ = nullptr;
    }
    if (hwnd_) {
        DestroyWindow(static_cast<HWND>(hwnd_));
        hwnd_ = nullptr;
    }
}

bool Window::pump() {
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) shouldClose_ = true;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return !shouldClose_;
}

void Window::present() { SwapBuffers(static_cast<HDC>(hdc_)); }

void Window::setVSync(bool on) {
    if (wglSwapIntervalEXT_) wglSwapIntervalEXT_(on ? 1 : 0);
}

void Window::toggleFullscreen() {
    HWND h = static_cast<HWND>(hwnd_);
    if (!h) return;

    if (!fullscreen_) {
        RECT rc = {};
        GetWindowRect(h, &rc);
        savedRect_[0] = rc.left;
        savedRect_[1] = rc.top;
        savedRect_[2] = rc.right;
        savedRect_[3] = rc.bottom;
        savedStyle_ = static_cast<long>(GetWindowLongA(h, GWL_STYLE));

        // The monitor the window is currently on, so a second screen works.
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) return;

        SetWindowLongA(h, GWL_STYLE,
                       savedStyle_ & ~static_cast<long>(WS_CAPTION | WS_THICKFRAME |
                                                        WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                                                        WS_SYSMENU));
        SetWindowPos(h, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        fullscreen_ = true;
    } else {
        SetWindowLongA(h, GWL_STYLE, savedStyle_);
        SetWindowPos(h, nullptr, savedRect_[0], savedRect_[1],
                     savedRect_[2] - savedRect_[0], savedRect_[3] - savedRect_[1],
                     SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        fullscreen_ = false;
    }
    // WM_SIZE follows and marks the resize, which the renderer picks up.
}

void Window::setTitle(const char* title) {
    if (hwnd_) SetWindowTextA(static_cast<HWND>(hwnd_), title);
}

bool Window::consumeResize() {
    bool r = resized_;
    resized_ = false;
    return r;
}

void Window::endFrame() {
    for (bool& p : input_.pressed) p = false;
    input_.mouseDX = 0;
    input_.mouseDY = 0;
    input_.wheel = 0;
}
