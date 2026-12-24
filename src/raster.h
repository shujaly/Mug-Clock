#pragma once
#include "common.h"

// A picture in memory: 32 bits a pixel, premultiplied, topmost row first. It has a device context, so that Windows can take it
// from there to the screen.
class Image {
public:
    int w = 0, h = 0;
    uint32_t* px = nullptr;
    HDC dc = nullptr;

    Image() = default;
    Image(int width, int height) { make(width, height); }
    Image(Image&& o) noexcept { swap(o); }
    Image& operator=(Image&& o) noexcept { swap(o); return *this; }
    ~Image() { free(); }

    bool make(int width, int height);
    void clear();
    void free();
    uint32_t* row(int y) { return px + static_cast<size_t>(y) * w; }
    const uint32_t* row(int y) const { return px + static_cast<size_t>(y) * w; }

private:
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ before_ = nullptr;
    void swap(Image& o) noexcept;
};

// Closed shapes made of straight lines. Curves are cut into lines when they are added.
class Path {
public:
    std::vector<Pt> pts;
    std::vector<uint32_t> ends;   // where each closed shape ends in `pts`

    void add(const std::vector<Pt>& shape) { pts.insert(pts.end(), shape.begin(), shape.end()); close(); }
    void close() { if (ends.empty() ? !pts.empty() : ends.back() != pts.size()) ends.push_back(static_cast<uint32_t>(pts.size())); }
    void add(const Path& other, Pt by);
    bool empty() const { return pts.empty(); }

    static Path rect(Box b, float radius = 0);
    static Path circle(Pt centre, float radius) { return rect({centre.x - radius, centre.y - radius, 2 * radius, 2 * radius}, radius); }
    static Path ellipse(Box b);
    // The band `width` wide that lies inside the edge of a rectangle.
    static Path frame(Box b, float radius, float width);
    // A line as thick as `width`. Ends are cut off straight, or round.
    static Path line(const std::vector<Pt>& points, float width, bool closed = false, bool roundEnds = false);
    // Corners rounded, by as much as there is room for.
    static std::vector<Pt> rounded(const std::vector<Pt>& points, float radius, bool closed);
};

// Draws on an image. Everything is in units of `scale` pixels.
class Canvas {
public:
    Image& to;
    float scale;
    Box clip;   // in units

    Canvas(Image& image, float scale_ = 1) : to(image), scale(scale_), clip{0, 0, image.w / scale_, image.h / scale_} {}

    void fill(const Path& path, Rgba colour, Pt at = {});
    // Fades from `colour` at `top` to nothing at `bottom`.
    void fade(const Path& path, Rgba colour, float top, float bottom);
    float snap(float v) const { return std::round(v * scale) / scale; }
    // Gives back the memory that drawing takes, until something is drawn again.
    static void rest();

private:
    void cover(const Path& path, Rgba colour, Pt at, const float* ramp);
};

// Puts `over` on top of `to`, `strength` 0 to 1.
void lay(Image& to, const Image& over, int x, int y, float strength = 1);
// A soft shadow in black of all that is in `of`, under it.
void shadow(Image& to, const Image& of, int x, int y, float radius, float strength);
