#pragma once
#include "settings.h"
#include <functional>

// The clock on the screen. A plain layered window: Windows keeps its picture and puts it on the screen, so that nothing at all runs
// here while it stands still. Clicks go through it, except while it can be moved.
class Overlay {
public:
    // It was dragged, or its size changed with the wheel.
    std::function<void(Place, float size)> moved;

    bool create(HINSTANCE instance);
    // Null for none. The mouse can take hold of it while it is loose.
    void show(const Clock* clock, bool loose);
    bool seen() const { return clock_ != nullptr; }
    void set(const Style& style, float size, Place place);
    // The part of the screen that it belongs to, in pixels.
    void within(const RECT& area);
    // Above everything else again.
    void raise();

private:
    HWND window_ = nullptr;
    const Clock* clock_ = nullptr;
    std::vector<Image> floors_;   // each is drawn when it is needed for the first time
    size_t floor_ = 0;
    Style style_;
    float size_ = 100;
    Place place_;
    RECT area_{0, 0, 1920, 1080};
    bool loose_ = false, shown_ = false, dragging_ = false, stale_ = true;
    bool hint_ = true;            // until it has been moved or resized once
    bool secret_ = false;         // it is left out of copies of the screen
    POINT hold_{};
    int fade_ = 255;

    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT, WPARAM, LPARAM);
    const Image& picture();
    void update();
    void push();
    void learned();
    POINT position() const;
    void drag(POINT mouse);
    int margin() const;
    SIZE extent() const;
};
