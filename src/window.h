// Win32 window plus an OpenGL 4.6 core-profile context, created directly
// through WGL so the project needs no windowing library.
#pragma once

#include <cstdint>

struct Input {
    bool down[256] = {};      // held this frame, indexed by virtual-key code
    bool pressed[256] = {};   // went down this frame
    float mouseX = 0, mouseY = 0;
    float mouseDX = 0, mouseDY = 0;
    float wheel = 0;
    bool leftDown = false;
    bool rightDown = false;
};

class Window {
public:
    ~Window();

    // Creates the window and a 4.6 core context. Returns false with a message
    // box on failure (old driver, no GL 4.6, ...).
    bool create(const char* title, int width, int height);
    void destroy();

    // Drains the message queue. Returns false once the user has asked to quit.
    bool pump();
    void present();
    void setVSync(bool on);
    void setTitle(const char* title);

    // Borderless fullscreen on whichever monitor the window is on. Alt+Enter
    // does this from inside the window procedure; this is here for callers
    // that want to start out fullscreen.
    void toggleFullscreen();
    bool fullscreen() const { return fullscreen_; }

    int width() const { return width_; }
    int height() const { return height_; }
    bool consumeResize();
    const Input& input() const { return input_; }
    void endFrame();  // clears per-frame edges (pressed / deltas / wheel)
    void requestClose() { shouldClose_ = true; }

private:
    static long long __stdcall wndProcThunk(void* hwnd, unsigned msg, unsigned long long wp,
                                            long long lp);
    long long handleMessage(void* hwnd, unsigned msg, unsigned long long wp, long long lp);

    void* hwnd_ = nullptr;
    void* hdc_ = nullptr;
    void* hglrc_ = nullptr;
    int width_ = 0, height_ = 0;
    bool resized_ = false;
    bool shouldClose_ = false;
    bool trackingMouse_ = false;
    // What to put back when leaving fullscreen. The style is a LONG and the
    // rect four ints, kept as plain types so this header stays free of
    // <windows.h>.
    bool fullscreen_ = false;
    long savedStyle_ = 0;
    int savedRect_[4] = {};
    float lastMouseX_ = 0, lastMouseY_ = 0;
    Input input_;
};
