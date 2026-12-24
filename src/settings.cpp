#include "settings.h"
#include <cstdio>
#include <shlobj.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {
std::wstring file() { return home() + L"settings.txt"; }

std::string readAll(const std::wstring& path) {
    std::string out;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") || !f) return out;
    char part[1024];
    while (const size_t n = std::fread(part, 1, sizeof part, f)) out.append(part, n);
    std::fclose(f);
    return out;
}

std::wstring shortcut() {
    PWSTR folder = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Startup, 0, nullptr, &folder))) out = std::wstring(folder) + L"\\Mug Clock.lnk";
    CoTaskMemFree(folder);
    return out;
}

std::wstring me() {
    std::wstring path(32768, 0);
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
}
}  // namespace

Settings Settings::load() {
    Settings s;
    const std::string all = readAll(file());
    for (size_t at = 0; at < all.size();) {
        const size_t end = std::min(all.find('\n', at), all.size());
        const std::string line = all.substr(at, end - at);
        at = end + 1;
        const size_t is = line.find('=');
        if (is == std::string::npos) continue;
        const std::string name = line.substr(0, is);
        const float v = std::strtof(line.c_str() + is + 1, nullptr);
        if (!std::isfinite(v)) continue;
        const int n = static_cast<int>(std::clamp(v, -1e6f, 1e6f));
        if (name == "look") s.style.look = static_cast<Look>(std::clamp(n, 0, 2));
        else if (name == "colour") s.style.colour = std::clamp(n, 0, static_cast<int>(std::size(kColours)) - 1);
        else if (name == "transparency") s.style.transparency = std::clamp(v, 0.f, 90.f) / 100;
        else if (name == "name") s.style.name = n != 0;
        else if (name == "size") s.size = std::clamp(v, kSmallest, kLargest);
        else if (name == "x") s.place.x = std::clamp(v, -1.f, 2.f);
        else if (name == "y") s.place.y = std::clamp(v, -1.f, 2.f);
        else if (name == "key") s.key = static_cast<UINT>(std::clamp(n, 0, 254));
        else if (name == "mods") s.mods = static_cast<UINT>(n) & (MOD_ALT | MOD_CONTROL | MOD_SHIFT);
    }
    return s;
}

void Settings::save() const {
    char text[512];
    const int n = std::snprintf(text, sizeof text, "look=%d\ncolour=%d\ntransparency=%.0f\nname=%d\nsize=%.0f\nx=%.4f\ny=%.4f\nkey=%u\nmods=%u\n", static_cast<int>(style.look), style.colour,
                                style.transparency * 100, style.name, size, place.x, place.y, key, mods);
    // written beside the old one first, so that there is always a whole one
    const std::wstring to = file(), fresh = to + L".new";
    FILE* f = nullptr;
    if (n <= 0 || _wfopen_s(&f, fresh.c_str(), L"wb") || !f) return;
    const bool all = std::fwrite(text, 1, static_cast<size_t>(n), f) == static_cast<size_t>(n);
    if (std::fclose(f) == 0 && all) MoveFileExW(fresh.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
}

bool startsWithWindows() {
    const std::wstring link = shortcut();
    if (link.empty() || GetFileAttributesW(link.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    // it may belong to another copy of the program
    ComPtr<IShellLinkW> shell;
    ComPtr<IPersistFile> disk;
    wchar_t to[MAX_PATH]{};
    return SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shell))) && SUCCEEDED(shell.As(&disk)) && SUCCEEDED(disk->Load(link.c_str(), STGM_READ)) &&
           SUCCEEDED(shell->GetPath(to, MAX_PATH, nullptr, SLGP_RAWPATH)) && !_wcsicmp(to, me().c_str());
}

bool startWithWindows(bool on) {
    const std::wstring link = shortcut();
    if (link.empty()) return false;
    if (!on) return DeleteFileW(link.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
    ComPtr<IShellLinkW> shell;
    ComPtr<IPersistFile> disk;
    return SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shell))) && SUCCEEDED(shell->SetPath(me().c_str())) && SUCCEEDED(shell->SetArguments(L"--quiet")) &&
           SUCCEEDED(shell->SetWorkingDirectory(home().c_str())) && SUCCEEDED(shell.As(&disk)) && SUCCEEDED(disk->Save(link.c_str(), TRUE));
}

std::wstring keyName(UINT key, UINT mods) {
    if (!key) return L"None";
    std::wstring s;
    if (mods & MOD_CONTROL) s += L"Ctrl+";
    if (mods & MOD_ALT) s += L"Alt+";
    if (mods & MOD_SHIFT) s += L"Shift+";
    if (key >= VK_F1 && key <= VK_F24) return s + L"F" + std::to_wstring(key - VK_F1 + 1);
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) return s + static_cast<wchar_t>(key);
    if (key >= VK_BROWSER_BACK && key <= VK_LAUNCH_APP2) {   // Windows takes these for letters
        static constexpr const wchar_t* kMedia[] = {L"Mute", L"Volume Down", L"Volume Up", L"Next Track", L"Previous Track", L"Stop", L"Play/Pause"};
        return s + (key >= VK_VOLUME_MUTE && key <= VK_MEDIA_PLAY_PAUSE ? kMedia[key - VK_VOLUME_MUTE] : L"Key " + std::to_wstring(key));
    }
    UINT scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC_EX);
    switch (key) {
    case VK_PAUSE: scan = 0x45; break;
    // these share a place on the keyboard with the number pad
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT: case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_NUMLOCK: case VK_DIVIDE: scan |= 0x100;
    }
    wchar_t name[64]{};
    if (GetKeyNameTextW(static_cast<LONG>((scan & 0xFF) << 16 | (scan & 0x100 ? 1 << 24 : 0)), name, 64) > 0) return s + name;
    return s + L"Key " + std::to_wstring(key);
}
