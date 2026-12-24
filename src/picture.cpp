#include "picture.h"
#include <numbers>
#include <wincodec.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {
ComPtr<IWICImagingFactory> codecs() {
    ComPtr<IWICImagingFactory> f;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
    return f;
}

float toLinear(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }
float toScreen(float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f; }

struct Lab { float l, a, b; };

Lab toLab(float r, float g, float b) {
    r = toLinear(r);
    g = toLinear(g);
    b = toLinear(b);
    const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    return {0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s, 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
            0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s};
}

Rgba fromLab(Lab v, float alpha) {
    const float l = v.l + 0.3963377774f * v.a + 0.2158037573f * v.b, m = v.l - 0.1055613458f * v.a - 0.0638541728f * v.b, s = v.l - 0.0894841775f * v.a - 1.2914855480f * v.b;
    const float l3 = l * l * l, m3 = m * m * m, s3 = s * s * s;
    auto out = [](float x) { return toScreen(std::clamp(x, 0.f, 1.f)); };
    return {out(4.0767416621f * l3 - 3.3077115913f * m3 + 0.2309699292f * s3), out(-1.2684380046f * l3 + 2.6097574011f * m3 - 0.3413193965f * s3),
            out(-0.0041960863f * l3 - 0.7034186147f * m3 + 1.7076147010f * s3), alpha};
}
constexpr float kTurn = std::numbers::pi_v<float> / 180;
}  // namespace

Rgba fromLch(Lch v, float alpha) { return fromLab({v.l, v.c * std::cos(v.h * kTurn), v.c * std::sin(v.h * kTurn)}, alpha); }

static bool read(IWICImagingFactory* wic, IWICBitmapDecoder* decoder, int height, Image& out) {
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> plain;
    ComPtr<IWICBitmapScaler> scaled;
    UINT w = 0, h = 0;
    if (FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || !w || !h || w > 8192 || h > 8192 || FAILED(wic->CreateFormatConverter(&plain)) ||
        FAILED(plain->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
        return false;
    const UINT toH = height > 0 ? static_cast<UINT>(height) : h, toW = std::max<UINT>(1, static_cast<UINT>(std::lround(static_cast<double>(w) * toH / h)));
    IWICBitmapSource* source = plain.Get();
    if (toH != h) {
        if (FAILED(wic->CreateBitmapScaler(&scaled)) || FAILED(scaled->Initialize(plain.Get(), toW, toH, WICBitmapInterpolationModeHighQualityCubic))) return false;
        source = scaled.Get();
    }
    if (!out.make(static_cast<int>(toW), static_cast<int>(toH))) return false;
    GdiFlush();
    return SUCCEEDED(source->CopyPixels(nullptr, toW * 4, toW * toH * 4, reinterpret_cast<BYTE*>(out.px)));
}

bool readPicture(const std::wstring& file, int height, Image& out) {
    const auto wic = codecs();
    ComPtr<IWICBitmapDecoder> decoder;
    return wic && SUCCEEDED(wic->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) && read(wic.Get(), decoder.Get(), height, out);
}

bool readPicture(const void* data, size_t size, int height, Image& out) {
    const auto wic = codecs();
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    return wic && SUCCEEDED(wic->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromMemory(static_cast<BYTE*>(const_cast<void*>(data)), static_cast<DWORD>(size))) &&
           SUCCEEDED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) && read(wic.Get(), decoder.Get(), height, out);
}

bool writePng(const Image& image, const std::wstring& file) {
    auto wic = codecs();
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<IWICFormatConverter> straight;
    if (!wic || FAILED(wic->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) || FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)))
        return false;
    frame->SetSize(image.w, image.h);
    GUID format = GUID_WICPixelFormat32bppBGRA;
    frame->SetPixelFormat(&format);
    if (FAILED(wic->CreateBitmapFromMemory(image.w, image.h, GUID_WICPixelFormat32bppPBGRA, image.w * 4, image.w * image.h * 4, reinterpret_cast<BYTE*>(image.px), &bitmap)) ||
        FAILED(wic->CreateFormatConverter(&straight)) || FAILED(straight->Initialize(bitmap.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
        return false;
    return SUCCEEDED(frame->WriteSource(straight.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

void recolour(Image& image, float hue, float strength) {
    constexpr float kFrom = 293;   // the violet of the pack
    uint32_t last = 0, became = 0;
    for (size_t i = 0, n = static_cast<size_t>(image.w) * image.h; i < n; ++i) {
        const uint32_t p = image.px[i];
        const uint32_t alpha = p >> 24;
        if (!alpha) continue;
        if (p == last) { image.px[i] = became; continue; }   // most of a card is one colour
        const float a = alpha / 255.f;
        const Lab v = toLab(std::min(1.f, ((p >> 16) & 255) / 255.f / a), std::min(1.f, ((p >> 8) & 255) / 255.f / a), std::min(1.f, (p & 255) / 255.f / a));
        const float c = std::hypot(v.a, v.b), h = std::atan2(v.b, v.a) / kTurn;
        const float from = std::remainder(h - kFrom, 360.f);
        last = p;
        if (c < 0.004f || std::abs(from) > 60) { became = p; continue; }
        const Rgba to = fromLch({v.l, c * strength, hue + from * 0.5f}, a);
        auto part = [&](float x) { return static_cast<uint32_t>(x * a * 255 + 0.5f); };
        image.px[i] = became = alpha << 24 | part(to.r) << 16 | part(to.g) << 8 | part(to.b);
    }
}
