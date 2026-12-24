#include "reader.h"
#include <unknwn.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>

using namespace winrt::Windows::Graphics::Imaging;
using winrt::Windows::Globalization::Language;
using winrt::Windows::Media::Ocr::OcrEngine;

namespace {
struct __declspec(uuid("5b0d3235-4dba-4d44-865e-8f1d0e4fd04d")) __declspec(novtable) Bytes : IUnknown {
    virtual HRESULT __stdcall GetBuffer(uint8_t** value, uint32_t* capacity) = 0;
};
}  // namespace

struct Reader::Engine {
    OcrEngine ocr{nullptr};
};

Reader::Reader() = default;
Reader::~Reader() = default;

bool Reader::able() {
    if (engine_) return true;
    try {
        OcrEngine ocr{nullptr};
        for (const wchar_t* tag : {L"en-US", L"en-GB", L"en"})
            if (!ocr) ocr = OcrEngine::TryCreateFromLanguage(Language(tag));
        if (!ocr) ocr = OcrEngine::TryCreateFromUserProfileLanguages();   // any Latin script will do, the names are all known
        if (!ocr) return false;
        engine_ = std::make_unique<Engine>(Engine{ocr});
        return true;
    } catch (const winrt::hresult_error&) {
        return false;
    }
}

void Reader::rest() { engine_.reset(); }

std::vector<std::wstring> Reader::read(const Grey& picture) {
    std::vector<std::wstring> lines;
    if (!able()) return lines;
    try {
        SoftwareBitmap bitmap(BitmapPixelFormat::Gray8, picture.w, picture.h);
        {
            const BitmapBuffer buffer = bitmap.LockBuffer(BitmapBufferAccessMode::Write);
            const auto held = buffer.CreateReference();
            uint8_t* to = nullptr;
            uint32_t size = 0;
            winrt::check_hresult(held.as<Bytes>()->GetBuffer(&to, &size));
            const BitmapPlaneDescription plane = buffer.GetPlaneDescription(0);
            for (int y = 0; y < picture.h; ++y) std::copy_n(picture.row(y), picture.w, to + plane.StartIndex + static_cast<size_t>(plane.Stride) * y);
        }
        for (const auto& line : engine_->ocr.RecognizeAsync(bitmap).get().Lines()) lines.emplace_back(line.Text());
    } catch (const winrt::hresult_error&) {
        engine_.reset();
    }
    return lines;
}
