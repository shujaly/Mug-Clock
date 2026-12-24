#include "behind.h"
#include <chrono>
#include <d3d11.h>
#include <dwmapi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Security.Authorization.AppCapabilityAccess.h>

using namespace winrt::Windows::Graphics::Capture;
using winrt::Windows::Graphics::SizeInt32;
using winrt::Windows::Graphics::DirectX::DirectXPixelFormat;
using winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice;
using winrt::Windows::Security::Authorization::AppCapabilityAccess::AppCapabilityAccessStatus;

namespace {
constexpr DWORD kPatience = 150;   // for an answer. The first one takes longer, but there will be another question
constexpr DWORD kIdle = 5000;      // without a question: then nobody needs to know any more
constexpr int kSilent = 60;        // questions in a row without an answer: something is wrong
constexpr int kTries = 3;
}  // namespace

struct Behind::Shared {
    uint64_t window;
    RECT part;
    uint64_t room;
    volatile LONG asked, answered;     // the number of the last question, and of the one that was answered last
    volatile LONG good, leave;
    uint32_t px[1];
};

bool Behind::open(HWND window, size_t pixels) {
    static LONG count = 0;
    wchar_t name[64], program[MAX_PATH];
    swprintf_s(name, L"Local\\MugClock-%lu-%ld", GetCurrentProcessId(), InterlockedIncrement(&count));
    if (const DWORD n = GetModuleFileNameW(nullptr, program, MAX_PATH); !n || n == MAX_PATH) return able_ = false;
    const std::wstring all = name;
    memory_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, static_cast<DWORD>(sizeof(Shared) + pixels * 4), name);
    ask_ = CreateEventW(nullptr, FALSE, FALSE, (all + L"-ask").c_str());
    done_ = CreateEventW(nullptr, FALSE, FALSE, (all + L"-done").c_str());
    shared_ = memory_ ? static_cast<Shared*>(MapViewOfFile(memory_, FILE_MAP_WRITE, 0, 0, 0)) : nullptr;
    std::wstring line = L"\"" + std::wstring(program) + L"\" --behind " + all;
    STARTUPINFOW how{sizeof how};
    PROCESS_INFORMATION made{};
    if (shared_ && ask_ && done_) {
        shared_->window = reinterpret_cast<uint64_t>(window);
        shared_->room = pixels;
        if (CreateProcessW(program, line.data(), nullptr, nullptr, FALSE, BELOW_NORMAL_PRIORITY_CLASS | CREATE_NO_WINDOW, nullptr, nullptr, &how, &made)) {
            CloseHandle(made.hThread);
            process_ = made.hProcess;
            window_ = window;
            room_ = pixels;
            silent_ = 0;
            return true;
        }
    }
    close();
    return able_ = false;
}

void Behind::close() {
    if (shared_) {
        shared_->leave = 1;
        if (ask_) SetEvent(ask_);
        UnmapViewOfFile(shared_);
        shared_ = nullptr;
    }
    for (HANDLE* h : {&process_, &memory_, &ask_, &done_}) {
        if (*h) CloseHandle(*h);
        *h = nullptr;
    }
}

bool Behind::copy(HWND window, const RECT& part, Image& out) {
    const int w = part.right - part.left, h = part.bottom - part.top;
    if (!able_ || w <= 0 || h <= 0) return false;
    const size_t pixels = static_cast<size_t>(w) * h;
    if (DWORD code = 1; process_ && WaitForSingleObject(process_, 0) == WAIT_OBJECT_0) {
        // it is gone because nobody asked for a while, or because it could not do it
        GetExitCodeProcess(process_, &code);
        close();
        if (code && ++failed_ >= kTries) return able_ = false;
    }
    if (process_ && (window != window_ || pixels > room_)) close();
    if (!process_ && !open(window, pixels)) return false;

    shared_->part = part;
    const LONG number = InterlockedIncrement(&shared_->asked);
    SetEvent(ask_);
    const HANDLE both[] = {done_, process_};
    while (shared_->answered != number)
        if (WaitForMultipleObjects(2, both, FALSE, kPatience) != WAIT_OBJECT_0) {
            if (++silent_ >= kSilent) {
                TerminateProcess(process_, 1);
                close();
                able_ = ++failed_ < kTries;
            }
            return false;
        }
    silent_ = failed_ = 0;
    if (!shared_->good || ((out.w != w || out.h != h) && !out.make(w, h))) return false;
    for (int y = 0; y < h; ++y) std::copy_n(shared_->px + static_cast<size_t>(y) * w, w, out.row(y));
    return true;
}

// ---- the second copy

namespace {
class Capture {
public:
    explicit Capture(HWND window) : window_(window) {
        // without this Windows would draw a frame around the game
        if (GraphicsCaptureAccess::RequestAccessAsync(GraphicsCaptureAccessKind::Borderless).get() != AppCapabilityAccessStatus::Allowed) throw winrt::hresult_access_denied();
        winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS, nullptr, 0,
                                               D3D11_SDK_VERSION, device_.put(), nullptr, context_.put()));
        winrt::com_ptr<::IInspectable> made;
        winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(device_.as<IDXGIDevice>().get(), made.put()));
        same_ = made.as<IDirect3DDevice>();
        GraphicsCaptureItem item{nullptr};
        winrt::check_hresult(winrt::get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>()->CreateForWindow(window, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi(item)));
        size_ = item.Size();
        // One picture at a time: the next one is only made when this one was taken, so it costs nothing to look at a few in a second.
        pool_ = Direct3D11CaptureFramePool::CreateFreeThreaded(same_, DirectXPixelFormat::B8G8R8A8UIntNormalized, 1, size_);
        session_ = pool_.CreateCaptureSession(item);
        session_.IsCursorCaptureEnabled(false);
        session_.IsBorderRequired(false);
        session_.StartCapture();
    }

    bool copy(const RECT& part, uint32_t* to) {
        // The one that waits here was made when the last one was taken. If that is long ago, there will be a newer one in a moment.
        Direct3D11CaptureFrame frame = pool_.TryGetNextFrame();
        if (frame && std::chrono::steady_clock::now().time_since_epoch() - frame.SystemRelativeTime() > std::chrono::milliseconds(150)) {
            frame.Close();
            frame = nullptr;
        }
        for (int i = 0; !frame && i < 8; ++i) {
            Sleep(8);
            frame = pool_.TryGetNextFrame();
        }
        if (!frame) return false;
        if (const SizeInt32 now = frame.ContentSize(); now != size_) {
            size_ = now;
            frame.Close();
            pool_.Recreate(same_, DirectXPixelFormat::B8G8R8A8UIntNormalized, 1, size_);
            return false;
        }
        winrt::com_ptr<ID3D11Texture2D> picture;
        winrt::check_hresult(frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>()->GetInterface(IID_PPV_ARGS(picture.put())));
        RECT all{};
        const LONG w = part.right - part.left, h = part.bottom - part.top;
        if (FAILED(DwmGetWindowAttribute(window_, DWMWA_EXTENDED_FRAME_BOUNDS, &all, sizeof all))) return false;
        const LONG x = part.left - all.left, y = part.top - all.top;
        if (x < 0 || y < 0 || x + w > size_.Width || y + h > size_.Height) return false;
        D3D11_TEXTURE2D_DESC now{};
        if (copy_) copy_->GetDesc(&now);
        if (now.Width != static_cast<UINT>(w) || now.Height != static_cast<UINT>(h)) {
            picture->GetDesc(&now);
            const D3D11_TEXTURE2D_DESC want{static_cast<UINT>(w), static_cast<UINT>(h), 1, 1, now.Format, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0};
            copy_ = nullptr;
            winrt::check_hresult(device_->CreateTexture2D(&want, nullptr, copy_.put()));
        }
        const D3D11_BOX box{static_cast<UINT>(x), static_cast<UINT>(y), 0, static_cast<UINT>(x + w), static_cast<UINT>(y + h), 1};
        context_->CopySubresourceRegion(copy_.get(), 0, 0, 0, 0, picture.get(), 0, &box);
        D3D11_MAPPED_SUBRESOURCE map{};
        winrt::check_hresult(context_->Map(copy_.get(), 0, D3D11_MAP_READ, 0, &map));
        for (LONG row = 0; row < h; ++row) std::copy_n(reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(map.pData) + static_cast<size_t>(row) * map.RowPitch), w, to + static_cast<size_t>(row) * w);
        context_->Unmap(copy_.get(), 0);
        return true;
    }

private:
    HWND window_;
    winrt::com_ptr<ID3D11Device> device_;
    winrt::com_ptr<ID3D11DeviceContext> context_;
    winrt::com_ptr<ID3D11Texture2D> copy_;
    IDirect3DDevice same_{nullptr};
    Direct3D11CaptureFramePool pool_{nullptr};
    GraphicsCaptureSession session_{nullptr};
    SizeInt32 size_{};
};
}  // namespace

int lookBehind(const wchar_t* name) {
    const std::wstring all = name;
    const winrt::handle memory(OpenFileMappingW(FILE_MAP_WRITE, FALSE, name));
    const winrt::handle ask(OpenEventW(SYNCHRONIZE, FALSE, (all + L"-ask").c_str())), done(OpenEventW(EVENT_MODIFY_STATE, FALSE, (all + L"-done").c_str()));
    if (!memory || !ask || !done) return 1;
    auto* const shared = static_cast<Behind::Shared*>(MapViewOfFile(memory.get(), FILE_MAP_WRITE, 0, 0, 0));
    if (!shared) return 1;
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        Capture capture(reinterpret_cast<HWND>(shared->window));
        while (WaitForSingleObject(ask.get(), kIdle) == WAIT_OBJECT_0 && !shared->leave) {
            const LONG number = shared->asked;
            const RECT part = shared->part;
            const uint64_t pixels = static_cast<uint64_t>(std::max(0L, part.right - part.left)) * std::max(0L, part.bottom - part.top);
            shared->good = pixels && pixels <= shared->room && capture.copy(part, shared->px);
            shared->answered = number;
            SetEvent(done.get());
        }
        return 0;
    } catch (const winrt::hresult_error&) {
        return shared->leave ? 0 : 1;
    }
}
