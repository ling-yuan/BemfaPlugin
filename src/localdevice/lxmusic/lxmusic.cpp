#include "lxmusic.h"

#include <windows.h>
#include <winhttp.h>

#include "../../bemfa/protocol.h"

namespace bemfa {
namespace {

void request_music(const wchar_t* path)
{
    const auto session = WinHttpOpen(L"BemfaPlugin/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
        return;
    WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000);
    const auto connection = WinHttpConnect(session, L"127.0.0.1", 23330, 0);
    const auto request = connection ? WinHttpOpenRequest(connection, L"GET", path,
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : nullptr;
    if (request) {
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        DWORD status = 0, size = sizeof(status);
        if (!WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)) ||
            !WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request, nullptr) ||
            !WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 nullptr, &status, &size, nullptr) || status >= 300)
            OutputDebugStringW(L"BemfaPlugin: LX Music request failed\n");
        WinHttpCloseHandle(request);
    }
    if (connection)
        WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
}

} // namespace

void LxMusicDevice::run(Action action) const
{
    switch (action) {
    case Action::play: request_music(L"/play"); break;
    case Action::pause: request_music(L"/pause"); break;
    case Action::next: request_music(L"/skip-next"); break;
    case Action::previous: request_music(L"/skip-prev"); break;
    default: break;
    }
}

} // namespace bemfa