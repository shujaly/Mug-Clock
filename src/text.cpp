#include "text.h"
#include <d2d1.h>
#include <dwrite_3.h>
#include <wrl/client.h>
#include <unordered_map>

using Microsoft::WRL::ComPtr;

namespace {
struct Fonts {
    ComPtr<IDWriteFactory6> factory;
    ComPtr<IDWriteFontCollection2> all;
    ComPtr<IDWriteTypography> figures;
    bool variable = false;
};
std::unique_ptr<Fonts> fonts;
std::unordered_map<std::wstring, text::Shape> kept;

bool ready() {
    if (fonts) return fonts->factory != nullptr;
    fonts = std::make_unique<Fonts>();
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory6), reinterpret_cast<IUnknown**>(fonts->factory.GetAddressOf())))) return false;
    fonts->factory->GetSystemFontCollection(FALSE, DWRITE_FONT_FAMILY_MODEL_TYPOGRAPHIC, &fonts->all);
    UINT32 at = 0;
    BOOL there = FALSE;
    if (fonts->all) fonts->all->FindFamilyName(L"Segoe UI Variable", &at, &there);
    fonts->variable = there;
    if (SUCCEEDED(fonts->factory->CreateTypography(&fonts->figures))) fonts->figures->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1});
    return true;
}

ComPtr<IDWriteTextFormat3> format(text::Face face, float size) {
    using text::Face;
    // the face for numbers on a clock is made for signs, and is read at a glance
    const bool sign = face == Face::Number;
    const float weight = face == Face::Text || face == Face::Figures ? 400.f : face == Face::Label ? 650.f : 600.f;
    const DWRITE_FONT_AXIS_VALUE axes[] = {{DWRITE_FONT_AXIS_TAG_WEIGHT, sign ? 700.f : weight}, {DWRITE_FONT_AXIS_TAG_OPTICAL_SIZE, std::clamp(size * 0.75f, 5.f, 36.f)}};
    ComPtr<IDWriteTextFormat3> f;
    fonts->factory->CreateTextFormat(sign ? L"Bahnschrift" : fonts->variable ? L"Segoe UI Variable" : L"Segoe UI", fonts->all.Get(), axes, sign ? 1 : 2, size, L"en-us", &f);
    return f;
}

// Takes the letters out of a line of text and turns their outlines into lines.
class Outlines final : public IDWriteTextRenderer, public ID2D1SimplifiedGeometrySink {
public:
    explicit Outlines(text::Shape& into) : into_(into) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(IDWritePixelSnapping) || id == __uuidof(IDWriteTextRenderer)) {
            *out = static_cast<IDWriteTextRenderer*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    // lives on the stack for as long as it is needed
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }

    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* off) override { *off = TRUE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* m) override { *m = {1, 0, 0, 1, 0, 0}; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* v) override { *v = 1; return S_OK; }

    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT, DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override {
        if (into_.cap == 0) {
            DWRITE_FONT_METRICS m;
            run->fontFace->GetMetrics(&m);
            into_.cap = run->fontEmSize * m.capHeight / m.designUnitsPerEm;
        }
        from_ = x;
        return run->fontFace->GetGlyphRunOutline(run->fontEmSize, run->glyphIndices, run->glyphAdvances, run->glyphOffsets, run->glyphCount, run->isSideways, run->bidiLevel & 1, this);
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override { return S_OK; }

    void STDMETHODCALLTYPE SetFillMode(D2D1_FILL_MODE) override {}
    void STDMETHODCALLTYPE SetSegmentFlags(D2D1_PATH_SEGMENT) override {}
    void STDMETHODCALLTYPE BeginFigure(D2D1_POINT_2F p, D2D1_FIGURE_BEGIN) override { add({p.x, p.y}); }
    void STDMETHODCALLTYPE AddLines(const D2D1_POINT_2F* p, UINT32 n) override { for (UINT32 i = 0; i < n; ++i) add({p[i].x, p[i].y}); }
    void STDMETHODCALLTYPE AddBeziers(const D2D1_BEZIER_SEGMENT* b, UINT32 n) override {
        for (UINT32 i = 0; i < n; ++i) {
            const Pt a = at_, c1{b[i].point1.x, b[i].point1.y}, c2{b[i].point2.x, b[i].point2.y}, d{b[i].point3.x, b[i].point3.y};
            const Pt e = a - c1 * 2 + c2, f = c1 - c2 * 2 + d;
            const float bend = std::max(std::hypot(e.x, e.y), std::hypot(f.x, f.y));
            const int steps = std::clamp(static_cast<int>(std::ceil(std::sqrt(0.75f * bend / 0.02f))), 1, 24);
            for (int k = 1; k <= steps; ++k) {
                const float t = static_cast<float>(k) / steps, u = 1 - t;
                add(a * (u * u * u) + c1 * (3 * u * u * t) + c2 * (3 * u * t * t) + d * (t * t * t));
            }
        }
    }
    void STDMETHODCALLTYPE EndFigure(D2D1_FIGURE_END) override { into_.path.close(); }
    HRESULT STDMETHODCALLTYPE Close() override { return S_OK; }

private:
    text::Shape& into_;
    float from_ = 0;
    Pt at_;
    void add(Pt p) { at_ = p; into_.path.pts.push_back({p.x + from_, p.y}); }
};
}  // namespace

namespace text {
const Shape& shape(std::wstring_view s, Face face, float size) {
    std::wstring key{static_cast<wchar_t>(L'a' + static_cast<int>(face)), static_cast<wchar_t>(std::lround(size * 32))};
    key += s;
    if (auto found = kept.find(key); found != kept.end()) return found->second;
    if (kept.size() > 1500) kept.clear();
    Shape& out = kept[key];
    if (!ready() || s.empty()) return out;
    ComPtr<IDWriteTextLayout> layout;
    if (auto f = format(face, size); !f || FAILED(fonts->factory->CreateTextLayout(s.data(), static_cast<UINT32>(s.size()), f.Get(), 10000, 1000, &layout))) return out;
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (face == Face::Figures && fonts->figures) layout->SetTypography(fonts->figures.Get(), {0, static_cast<UINT32>(s.size())});
    Outlines outlines(out);
    layout->Draw(nullptr, &outlines, 0, 0);
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    out.width = m.widthIncludingTrailingWhitespace;
    return out;
}

float draw(Canvas& c, std::wstring_view s, Face face, float size, Rgba colour, Pt at, Align align) {
    const Shape& t = shape(s, face, size);
    const float x = align == Align::Left ? at.x : align == Align::Centre ? at.x - t.width / 2 : at.x - t.width;
    // the base line on a whole pixel keeps the feet of the letters sharp
    c.fill(t.path, colour, {x, c.snap(at.y + t.cap / 2)});
    return t.width;
}

float drawWithin(Canvas& c, std::wstring_view s, Face face, float size, Rgba colour, Pt at, float room) {
    if (width(s, face, size) <= room) return draw(c, s, face, size, colour, at);
    std::wstring cut(s);
    while (!cut.empty() && width(cut + L"…", face, size) > room) cut.pop_back();
    while (!cut.empty() && cut.back() == L' ') cut.pop_back();
    return draw(c, cut + L"…", face, size, colour, at);
}

void release() {
    kept = {};
    fonts.reset();
}
}  // namespace text
