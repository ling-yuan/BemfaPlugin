#include <windows.h>

#include "connection_status.h"

#include "../ui/dialogs.h"

#include <filesystem>
#include <fstream>
#include <optional>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {

using bemfa::Settings;

std::string ascii_field(HWND window, int control)
{
    wchar_t buffer[bemfa::field_limit + 2]{};
    GetDlgItemTextW(window, control, buffer, static_cast<int>(std::size(buffer)));
    std::string value;
    for (const auto ch : std::wstring_view(buffer))
        value += ch < 127 ? static_cast<char>(ch) : '\x7f';
    return std::string(bemfa::trim(value));
}

void set_field(HWND window, int control, const std::string& value)
{
    const std::wstring wide(value.begin(), value.end());
    SendDlgItemMessageW(window, control, EM_SETLIMITTEXT, bemfa::field_limit, 0);
    SetDlgItemTextW(window, control, wide.c_str());
}

struct Options {
    Settings original;
    std::filesystem::path path;
    std::optional<Settings> saved;
};

bool save(const std::filesystem::path& path, const Settings& settings)
{
    if (path.empty())
        return false;
    auto temp = path;
    temp += L".tmp";
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    output << "BEMFA_UID=" << settings.uid << '\n'
           << "ComputerTopic=" << settings.computer << '\n'
           << "LxMusicTopic=" << settings.music << '\n';
    output.close();
    if (output && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

Settings load(const std::filesystem::path& path)
{
    Settings settings;
    std::ifstream input(path, std::ios::binary);
    for (std::string line; std::getline(input, line);) {
        const auto equals = line.find('=');
        if (equals == line.npos) continue;
        const auto key = std::string_view(line).substr(0, equals);
        const auto value = bemfa::trim(std::string_view(line).substr(equals + 1));
        if (key == "BEMFA_UID") settings.uid = value;
        if (key == "ComputerTopic") settings.computer = value;
        if (key == "LxMusicTopic") settings.music = value;
    }
    return bemfa::valid_settings(settings) ? settings : Settings{};
}

INT_PTR CALLBACK settings_dialog(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    auto* options = reinterpret_cast<Options*>(GetWindowLongPtrW(window, DWLP_USER));
    if (message == WM_INITDIALOG) {
        options = reinterpret_cast<Options*>(lparam);
        SetWindowLongPtrW(window, DWLP_USER, lparam);
        set_field(window, IDC_UID, options->original.uid);
        set_field(window, IDC_COMPUTER, options->original.computer);
        set_field(window, IDC_MUSIC, options->original.music);
        SetDlgItemTextW(window, IDC_STATE, bemfa::connection_detail(bemfa::service_state()));
        SetTimer(window, 1, 500, nullptr);
        return TRUE;
    }
    if (message == WM_TIMER && wparam == 1) {
        SetDlgItemTextW(window, IDC_STATE, bemfa::connection_detail(bemfa::service_state()));
        return TRUE;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(wparam) == IDCANCEL)) {
        EndDialog(window, IDCANCEL);
        return TRUE;
    }
    if (message != WM_COMMAND || LOWORD(wparam) != IDOK || !options)
        return FALSE;

    try {
        Settings settings{ascii_field(window, IDC_UID), ascii_field(window, IDC_COMPUTER),
                          ascii_field(window, IDC_MUSIC)};
        if (!bemfa::valid_settings(settings)) {
            MessageBoxW(window, L"请输入有效的 UID 和 Topic。两个设备的 Topic 不能相同。",
                        L"巴法云设置", MB_OK | MB_ICONWARNING);
            return TRUE;
        }
        if (settings != options->original) {
            if (!save(options->path, settings)) {
                MessageBoxW(window, L"无法保存配置。请检查 TrafficMonitor 插件配置目录的写入权限。",
                            L"巴法云设置", MB_OK | MB_ICONERROR);
                return TRUE;
            }
            options->saved = std::move(settings);
        }
        EndDialog(window, IDOK);
    } catch (...) {
        MessageBoxW(window, L"无法处理插件设置。", L"巴法云设置", MB_OK | MB_ICONERROR);
    }
    return TRUE;
}

class Plugin final : public ITMPlugin {
public:
    IPluginItem* GetItem(int index) override { return index == 0 ? &status_ : nullptr; }
    void DataRequired() override { status_.update(bemfa::service_state()); }
    const wchar_t* GetTooltipInfo() override { return status_.detail(); }

    const wchar_t* GetInfo(PluginInfoIndex index) override
    {
        switch (index) {
        case TMI_NAME: return L"巴法云远程控制";
        case TMI_DESCRIPTION: return L"通过巴法云控制电脑音量、关机和落雪音乐。";
        case TMI_VERSION: return L"1.0.0";
        default: return L"";
        }
    }

    void OnExtenedInfo(ExtendedInfoIndex index, const wchar_t* data) override
    {
        if (index != EI_CONFIG_DIR || !data || !*data)
            return;
        try {
            path_ = std::filesystem::path(data) / L"BemfaPlugin.ini";
            settings_ = load(path_);
            bemfa::configure_service(settings_);
        } catch (...) {
            OutputDebugStringW(L"BemfaPlugin: cannot initialize service\n");
        }
    }

    OptionReturn ShowOptionsDialog(void* parent) override
    {
        try {
            Options options{settings_, path_, std::nullopt};
            const auto result = DialogBoxParamW(reinterpret_cast<HINSTANCE>(&__ImageBase),
                MAKEINTRESOURCEW(IDD_SETTINGS), static_cast<HWND>(parent), settings_dialog,
                reinterpret_cast<LPARAM>(&options));
            if (result == IDOK && options.saved) {
                settings_ = std::move(*options.saved);
                bemfa::configure_service(settings_);
                return OR_OPTION_CHANGED;
            }
        } catch (...) {
            MessageBoxW(static_cast<HWND>(parent), L"无法应用插件设置。",
                        L"巴法云设置", MB_OK | MB_ICONERROR);
        }
        return OR_OPTION_UNCHANGED;
    }

private:
    bemfa::ConnectionStatus status_;
    std::filesystem::path path_;
    Settings settings_;
};

} // namespace

extern "C" __declspec(dllexport) ITMPlugin* TMPluginGetInstance()
{
    static Plugin plugin;
    return &plugin;
}