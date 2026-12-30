#pragma once

#include <windows.h>
#include <PluginInterface.h>

#include "../bemfa/service.h"

#include <atomic>
#include <algorithm>
#include <initializer_list>

namespace bemfa {

inline const wchar_t* connection_detail(State state)
{
    switch (state) {
    case State::connecting: return L"巴法云：正在连接";
    case State::subscribing: return L"巴法云：等待订阅应答";
    case State::online: return L"巴法云：在线";
    case State::rejected: return L"巴法云：订阅失败";
    case State::offline: return L"巴法云：连接断开，等待重试";
    default: return L"巴法云：未启用";
    }
}

class ConnectionStatus final : public IPluginItem {
public:
    void update(State state) { state_ = state; }
    const wchar_t* detail() const { return connection_detail(state_); }

    const wchar_t* GetItemName() const override { return L"巴法云连接状态"; }
    const wchar_t* GetItemId() const override { return L"BemfaPlugin.ConnectionStatus"; }
    const wchar_t* GetItemLableText() const override { return L""; }
    const wchar_t* GetItemValueSampleText() const override { return L""; }
    const wchar_t* GetItemValueText() const override { return L""; }
    bool IsCustomDraw() const override { return true; }
    int GetItemWidth() const override { return 18; }

    void DrawItem(void* context, int x, int y, int width, int height, bool dark) override
    {
        const auto dc = static_cast<HDC>(context);
        const int size = std::min(width, height);
        if (!dc || size < 8) return;
        const auto pen = CreatePen(PS_SOLID, stroke(size), color(dark));
        if (!pen) return;
        const auto previous = SelectObject(dc, pen);
        if (previous && previous != HGDI_ERROR) {
            draw(x, y, width, height, [dc](POINT first, POINT second) {
                const POINT points[]{first, second};
                Polyline(dc, points, 2);
            });
            SelectObject(dc, previous);
        }
        DeleteObject(pen);
    }

    bool DrawItemEx(IPluginDrawer* drawer, int x, int y, int width, int height, bool dark) override
    {
        const int size = std::min(width, height);
        if (!drawer || size < 8) return false;
        draw(x, y, width, height, [&](POINT first, POINT second) {
            drawer->DrawLine(first.x, first.y, second.x, second.y, color(dark), stroke(size));
        });
        return true;
    }

private:
    static int stroke(int size) { return std::max(1, (size + 6) / 12); }
    static COLORREF color(bool dark) { return dark ? RGB(245, 245, 245) : RGB(31, 31, 31); }

    template<class DrawLine>
    void draw(int x, int y, int width, int height, DrawLine draw_line) const
    {
        const int size = std::min(width, height);
        const int left = x + (width - size) / 2;
        const int top = y + (height - size) / 2;
        // All glyphs use the same 16-unit grid, inset to leave room for the stroke.
        const auto scale = [=](POINT point) -> POINT {
            return {left + (point.x * size + 8) / 16, top + (point.y * size + 8) / 16};
        };
        const auto line = [&](std::initializer_list<POINT> points) {
            for (auto current = points.begin(); current + 1 != points.end(); ++current)
                draw_line(scale(*current), scale(*(current + 1)));
        };
        switch (state_.load()) {
        case State::connecting:
            line({{8, 2}, {12, 4}, {14, 8}, {12, 12}, {8, 14}, {4, 12}, {2, 8}, {4, 4}, {8, 2}});
            line({{8, 5}, {8, 8}, {10, 9}});
            break;
        case State::subscribing:
            line({{8, 2}, {8, 10}});
            line({{5, 7}, {8, 10}, {11, 7}});
            line({{3, 10}, {3, 13}, {13, 13}, {13, 10}});
            break;
        case State::online:
            line({{3, 8}, {7, 12}, {13, 4}});
            break;
        case State::rejected:
            line({{4, 4}, {12, 12}});
            line({{12, 4}, {4, 12}});
            break;
        case State::offline:
            line({{3, 7}, {5, 4}, {8, 3}, {11, 4}, {13, 7}});
            line({{13, 3}, {13, 7}, {9, 7}});
            line({{13, 9}, {11, 12}, {8, 13}, {5, 12}, {3, 9}});
            line({{3, 13}, {3, 9}, {7, 9}});
            break;
        default:
            line({{6, 4}, {6, 12}});
            line({{10, 4}, {10, 12}});
            break;
        }
    }

    std::atomic<State> state_{State::unconfigured};
};

} // namespace bemfa