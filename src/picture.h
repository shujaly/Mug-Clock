#pragma once
#include "raster.h"

// Pictures from files, through what Windows has built in.

// Reads a picture and makes it `height` pixels high, or leaves it as it is at 0. From a file, or from memory.
bool readPicture(const std::wstring& file, int height, Image& out);
bool readPicture(const void* data, size_t size, int height, Image& out);
bool writePng(const Image& image, const std::wstring& file);
// Turns everything violet into another hue. Black, white and red stay what they are.
void recolour(Image& image, float hue, float strength);

struct Lch { float l, c, h; };
Rgba fromLch(Lch v, float alpha = 1);
