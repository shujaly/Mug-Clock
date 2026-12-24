#pragma once
#include "view.h"

// The settings window: a frame around the view.
class Window {
public:
    View view;
    std::function<void(bool)> opened;

    bool open(HINSTANCE instance);
    void close();
    void refresh();
    HWND handle() const { return window_; }

private:
    HWND window_ = nullptr;
    Image picture_;
    float scale_ = 1;
    bool tracking_ = false, moving_ = false;
    uint64_t last_ = 0;

    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT, WPARAM, LPARAM);
    void touched();
    Pt at(LPARAM) const;
};
