#include <windows.h>
#include <PluginInterface.h>

#include "../src/ui/dialogs.h"
#include "../src/trafficmonitor/connection_status.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <string_view>

namespace {

bool save_options = true;
bool observed = false;

std::wstring control_text(HWND window, int control)
{
    wchar_t text[129]{};
    GetDlgItemTextW(window, control, text, static_cast<int>(std::size(text)));
    return text;
}

LRESULT CALLBACK inspect_dialog(int code, WPARAM wparam, LPARAM lparam)
{
    if (code == HCBT_ACTIVATE) {
        const auto window = reinterpret_cast<HWND>(wparam);
        const auto uid = GetDlgItem(window, IDC_UID);
        if (uid && GetDlgItem(window, IDC_COMPUTER) && GetDlgItem(window, IDC_MUSIC)) {
            observed = (GetWindowLongPtrW(uid, GWL_STYLE) & ES_PASSWORD) != 0 &&
                control_text(window, IDC_UID).empty() &&
                control_text(window, IDC_COMPUTER) == (save_options ? L"computer009" : L"office009") &&
                control_text(window, IDC_MUSIC) == (save_options ? L"lxmusic009" : L"");
            SetDlgItemTextW(window, IDC_COMPUTER, save_options ? L"office009" : L"discard009");
            SetDlgItemTextW(window, IDC_MUSIC, L"");
            PostMessageW(window, WM_COMMAND, save_options ? IDOK : IDCANCEL, 0);
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

struct TempDirectory {
    std::filesystem::path path;
    ~TempDirectory() { std::error_code error; std::filesystem::remove_all(path, error); }
};

bool verify_icons()
{
    const auto dc = CreateCompatibleDC(nullptr);
    const auto screen = GetDC(nullptr);
    const auto bitmap = CreateCompatibleBitmap(screen, 32, 32);
    ReleaseDC(nullptr, screen);
    const auto previous = dc && bitmap ? SelectObject(dc, bitmap) : nullptr;
    bool valid = previous && previous != HGDI_ERROR;
    bemfa::ConnectionStatus status;
    using bemfa::State;
    for (const bool dark : {false, true}) {
        if (!valid) break;
        std::set<std::string> masks;
        const auto background = dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
        for (const auto state : {State::unconfigured, State::connecting, State::subscribing,
                                 State::online, State::rejected, State::offline}) {
            PatBlt(dc, 0, 0, 32, 32, dark ? BLACKNESS : WHITENESS);
            status.update(state);
            status.DrawItem(dc, 7, 9, 18, 14, dark);
            std::string mask;
            std::size_t painted = 0;
            for (int row = 0; row < 32; ++row) {
                for (int column = 0; column < 32; ++column) {
                    if (GetPixel(dc, column, row) == background) {
                        mask += '0';
                        continue;
                    }
                    mask += '1';
                    ++painted;
                    if (column < 7 || column >= 25 || row < 9 || row >= 23) valid = false;
                }
            }
            if (painted < 5 || !masks.insert(mask).second) valid = false;
        }
    }
    if (previous && previous != HGDI_ERROR) SelectObject(dc, previous);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    return valid;
}

int verify(ITMPlugin& plugin)
{
    using namespace std::literals;
    auto* item = plugin.GetItem(0);
    plugin.DataRequired();
    if (!item || plugin.GetItem(-1) || plugin.GetItem(1) || item != plugin.GetItem(0) ||
        item->GetItemId() != L"BemfaPlugin.ConnectionStatus"sv ||
        item->GetItemName() != L"巴法云连接状态"sv || !item->IsCustomDraw() ||
        item->GetItemWidth() != 18 || *item->GetItemLableText() || *item->GetItemValueText() ||
        plugin.GetTooltipInfo() != L"巴法云：未启用"sv) {
        std::cerr << "Connection status item mismatch\n";
        return 7;
    }
    if (!verify_icons()) {
        std::cerr << "Connection icons are blank, duplicate, or out of bounds\n";
        return 8;
    }

    const auto directory = std::filesystem::temp_directory_path() /
        (L"BemfaPlugin-options-" + std::to_wstring(GetCurrentProcessId()));
    if (!std::filesystem::create_directory(directory)) return 3;
    const TempDirectory temporary{directory};
    plugin.OnExtenedInfo(ITMPlugin::EI_CONFIG_DIR, directory.c_str());

    const auto hook = SetWindowsHookExW(WH_CBT, inspect_dialog, nullptr, GetCurrentThreadId());
    if (!hook) return 4;
    const auto changed = plugin.ShowOptionsDialog(nullptr);
    const auto saved = observed;
    plugin.OnExtenedInfo(ITMPlugin::EI_CONFIG_DIR, directory.c_str());
    save_options = observed = false;
    const auto cancelled = plugin.ShowOptionsDialog(nullptr);
    UnhookWindowsHookEx(hook);

    std::ifstream file(directory / L"BemfaPlugin.ini", std::ios::binary);
    const std::string contents{std::istreambuf_iterator<char>(file), {}};
    if (!saved || !observed || changed != ITMPlugin::OR_OPTION_CHANGED ||
        cancelled != ITMPlugin::OR_OPTION_UNCHANGED ||
        contents != "BEMFA_UID=\nComputerTopic=office009\nLxMusicTopic=\n") {
        std::cerr << "Options save/reload/cancel mismatch\n";
        return 5;
    }
    return 0;
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc != 2) return 1;
    const auto module = LoadLibraryW(argv[1]);
    if (!module) return 2;
#pragma warning(suppress:4191)
    const auto instance = reinterpret_cast<ITMPlugin*(*)()>(GetProcAddress(module, "TMPluginGetInstance"));
    auto* plugin = instance ? instance() : nullptr;
    const auto result = plugin && plugin == instance() ? verify(*plugin) : 6;
    FreeLibrary(module);
    return result;
}