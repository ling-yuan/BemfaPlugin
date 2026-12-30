#include "computer.h"

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include "../../bemfa/protocol.h"
#include "../../ui/dialogs.h"

#include <algorithm>
#include <cmath>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace bemfa {
namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using Microsoft::WRL::ComPtr;

void change_volume(int delta)
{
    const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized))
        return;
    {
        ComPtr<IMMDeviceEnumerator> enumerator;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioEndpointVolume> volume;
        float current = 0;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                       IID_PPV_ARGS(enumerator.GetAddressOf()))) &&
            SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) &&
            SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                       reinterpret_cast<void**>(volume.GetAddressOf()))) &&
            SUCCEEDED(volume->GetMasterVolumeLevelScalar(&current))) {
            const auto percent = static_cast<int>(std::nearbyint(current * 100.0));
            const auto target = std::clamp(percent + delta, 0, 100);
            if (FAILED(volume->SetMasterVolumeLevelScalar(target / 100.0f, nullptr)))
                OutputDebugStringW(L"BemfaPlugin: cannot set system volume\n");
        } else {
            OutputDebugStringW(L"BemfaPlugin: cannot read system volume\n");
        }
    }
    CoUninitialize();
}

void shutdown_computer()
{
    wchar_t executable[MAX_PATH];
    const auto length = GetSystemDirectoryW(executable, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return;
    const std::wstring path = std::wstring(executable) + L"\\shutdown.exe";
    wchar_t command[] = L"shutdown.exe /sg /f /t 0";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (CreateProcessW(path.c_str(), command, nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                       nullptr, nullptr, &startup, &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    } else {
        OutputDebugStringW(L"BemfaPlugin: cannot start shutdown.exe\n");
    }
}

} // namespace

ComputerDevice::~ComputerDevice() { cancel(); }

void ComputerDevice::cancel()
{
    due_ = {};
    if (dialog_)
        DestroyWindow(dialog_);
}

void ComputerDevice::pump()
{
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (!dialog_ || !IsDialogMessageW(dialog_, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    const auto now = Clock::now();
    if (due_ != Clock::time_point{} && now >= due_) {
        due_ = {};
        dialog_ = CreateDialogParamW(reinterpret_cast<HINSTANCE>(&__ImageBase),
            MAKEINTRESOURCEW(IDD_SHUTDOWN), nullptr, dialog_proc, reinterpret_cast<LPARAM>(this));
        if (dialog_) {
            deadline_ = Clock::now() + 30s;
            ShowWindow(dialog_, SW_SHOW);
        }
    }
    if (dialog_) {
        const auto remaining = std::chrono::ceil<std::chrono::seconds>(deadline_ - now).count();
        if (remaining <= 0) {
            DestroyWindow(dialog_);
            shutdown_computer();
        } else if (remaining != displayed_) {
            displayed_ = remaining;
            const auto text = L"电脑将在 " + std::to_wstring(remaining) + L" 秒后关机。";
            SetDlgItemTextW(dialog_, IDC_COUNTDOWN, text.c_str());
        }
    }
}

bool ComputerDevice::run(Action action)
{
    switch (action) {
    case Action::louder: change_volume(10); return true;
    case Action::quieter: change_volume(-10); return true;
    case Action::shutdown:
        if (!dialog_ && due_ == Clock::time_point{})
            due_ = Clock::now() + 10s;
        return true;
    default: return false;
    }
}

INT_PTR CALLBACK ComputerDevice::dialog_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(window, DWLP_USER, lparam);
        return TRUE;
    }
    if (message == WM_NCDESTROY) {
        auto* self = reinterpret_cast<ComputerDevice*>(GetWindowLongPtrW(window, DWLP_USER));
        self->dialog_ = nullptr;
        self->displayed_ = -1;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(wparam) == IDCANCEL)) {
        DestroyWindow(window);
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(wparam) == IDOK) {
        DestroyWindow(window);
        shutdown_computer();
        return TRUE;
    }
    return FALSE;
}

} // namespace bemfa