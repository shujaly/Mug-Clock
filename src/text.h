#pragma once
#include "raster.h"

// Letters, as shapes that a canvas can fill.
namespace text {
enum class Face : wchar_t { Text, Strong, Figures, Label, Number };
enum class Align { Left, Centre, Right };

struct Shape {
    Path path;        // from the left end of the base line
    float width = 0;
    float cap = 0;    // how high a capital is
};

const Shape& shape(std::wstring_view s, Face face, float size);
inline float width(std::wstring_view s, Face face, float size) { return shape(s, face, size).width; }

// `at`: the left end, middle or right end of the text, half-way up its capitals. Returns the width.
float draw(Canvas& c, std::wstring_view s, Face face, float size, Rgba colour, Pt at, Align align = Align::Left);
// Cut off with an ellipsis where it is wider than `room`.
float drawWithin(Canvas& c, std::wstring_view s, Face face, float size, Rgba colour, Pt at, float room);

// Gives back all that was kept for the next time.
void release();
}
