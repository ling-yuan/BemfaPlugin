#pragma once

#include <windows.h>
#include <chrono>

namespace bemfa {

enum class Action;

class ComputerDevice {
public:
    ~ComputerDevice();
    void cancel();
    void pump();
    bool run(Action action);

private:
    static INT_PTR CALLBACK dialog_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    HWND dialog_ = nullptr;
    std::chrono::steady_clock::time_point due_{}, deadline_{};
    long long displayed_ = -1;
};

} // namespace bemfa