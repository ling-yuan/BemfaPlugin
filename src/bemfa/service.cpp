#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "../localdevice/devices.h"
#include "service.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace bemfa {
namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

struct Service {
    std::mutex mutex;
    Settings settings;
    std::atomic_uint generation{0};
    std::atomic<State> state{State::unconfigured};
    bool started = false;
};

Service& service()
{
    // TrafficMonitor has no unload callback. The worker and its state live until process exit.
    static auto* instance = new Service;
    return *instance;
}

class Socket {
public:
    explicit Socket(SOCKET value) : value_(value) {}
    ~Socket() { if (value_ != INVALID_SOCKET) closesocket(value_); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    SOCKET get() const { return value_; }
private:
    SOCKET value_;
};

bool active(unsigned generation) { return service().generation == generation; }

int ready(SOCKET socket, bool writing)
{
    fd_set io, errors;
    FD_ZERO(&io);
    FD_ZERO(&errors);
    FD_SET(socket, &io);
    FD_SET(socket, &errors);
    timeval wait{0, 200000};
    const auto result = select(0, writing ? nullptr : &io, writing ? &io : nullptr, &errors, &wait);
    return result < 0 || FD_ISSET(socket, &errors) ? -1 : result;
}

bool connect_socket(SOCKET socket, const addrinfo& address, unsigned generation, Devices& devices)
{
    u_long nonblocking = 1;
    if (socket == INVALID_SOCKET || ioctlsocket(socket, FIONBIO, &nonblocking) != 0)
        return false;
    if (connect(socket, address.ai_addr, static_cast<int>(address.ai_addrlen)) == 0)
        return true;
    if (WSAGetLastError() != WSAEWOULDBLOCK)
        return false;
    const auto deadline = Clock::now() + 15s;
    while (active(generation) && Clock::now() < deadline) {
        devices.pump();
        const auto result = ready(socket, true);
        if (result == 0)
            continue;
        int error = 0, length = sizeof(error);
        return result > 0 && getsockopt(socket, SOL_SOCKET, SO_ERROR,
            reinterpret_cast<char*>(&error), &length) == 0 && error == 0;
    }
    return false;
}

bool send_all(SOCKET socket, std::string_view message, unsigned generation, Devices& devices)
{
    const auto deadline = Clock::now() + 5s;
    while (!message.empty() && active(generation) && Clock::now() < deadline) {
        devices.pump();
        const auto result = ready(socket, true);
        if (result < 0) return false;
        if (result == 0) continue;
        const auto count = send(socket, message.data(), static_cast<int>(message.size()), 0);
        if (count < 0 && WSAGetLastError() == WSAEWOULDBLOCK) continue;
        if (count <= 0) return false;
        message.remove_prefix(count);
    }
    return message.empty();
}

void session(SOCKET socket, const Settings& settings, const std::string& subscription,
             unsigned generation, Devices& devices)
{
    service().state = State::subscribing;
    if (!send_all(socket, subscription, generation, devices))
        return;
    auto heartbeat = Clock::now() + 55s;
    Frames frames;
    while (active(generation)) {
        devices.pump();
        if (Clock::now() >= heartbeat) {
            if (!send_all(socket, "ping\r\n", generation, devices)) return;
            heartbeat = Clock::now() + 55s;
        }
        const auto result = ready(socket, false);
        if (result < 0) return;
        if (result == 0) continue;
        char buffer[4096];
        const auto count = recv(socket, buffer, sizeof(buffer), 0);
        if (count < 0 && WSAGetLastError() == WSAEWOULDBLOCK) continue;
        if (count <= 0 || !frames.feed({buffer, static_cast<std::size_t>(count)}, [&](std::string_view line) {
            if (!active(generation)) return;
            if (line == "cmd=1&res=1" || line == "res=1&cmd=1")
                service().state = State::online;
            else if (line.starts_with("cmd=1&res=") && line.find("&topic=") == line.npos)
                service().state = State::rejected;
            const auto action = route(settings, line);
            if (action != Action::none) {
                service().state = State::online;
                devices.run(action);
            }
        })) return;
    }
}

void worker()
{
    WSADATA winsock{};
    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0) {
        service().state = State::offline;
        return;
    }
    Devices devices;
    unsigned previous = 0;
    for (;;) {
        Settings settings;
        unsigned generation;
        {
            std::lock_guard lock(service().mutex);
            settings = service().settings;
            generation = service().generation;
        }
        if (generation != previous) {
            devices.cancel();
            previous = generation;
        }
        const auto subscription = subscribe(settings);
        if (subscription.empty()) {
            service().state = State::unconfigured;
            std::this_thread::sleep_for(200ms);
            continue;
        }
        service().state = State::connecting;
        addrinfo hints{};
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        addrinfo* addresses = nullptr;
        if (getaddrinfo("bemfa.com", "8344", &hints, &addresses) == 0) {
            for (auto* address = addresses; address && active(generation); address = address->ai_next) {
                Socket socket(::socket(address->ai_family, address->ai_socktype, address->ai_protocol));
                if (connect_socket(socket.get(), *address, generation, devices)) {
                    session(socket.get(), settings, subscription, generation, devices);
                    break;
                }
            }
            freeaddrinfo(addresses);
        }
        const auto retry = Clock::now() + 5s;
        if (active(generation)) service().state = State::offline;
        while (active(generation) && Clock::now() < retry) {
            devices.pump();
            std::this_thread::sleep_for(200ms);
        }
    }
}

} // namespace

void configure_service(const Settings& settings)
{
    auto& instance = service();
    std::lock_guard lock(instance.mutex);
    if (instance.settings != settings) {
        instance.settings = settings;
        ++instance.generation;
    }
    if (!instance.started && !subscribe(settings).empty()) {
        HMODULE module;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(&__ImageBase), &module)) {
            instance.state = State::offline;
            return;
        }
        std::thread([] {
            try { worker(); }
            catch (...) { service().state = State::offline; }
        }).detach();
        instance.started = true;
    }
}

State service_state() { return service().state; }

} // namespace bemfa