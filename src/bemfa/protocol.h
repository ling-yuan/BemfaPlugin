#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace bemfa {

inline constexpr std::size_t field_limit = 128;

struct Settings {
    std::string uid;
    std::string computer = "computer009";
    std::string music = "lxmusic009";

    bool operator==(const Settings&) const = default;
};

enum class Action { none, louder, quieter, shutdown, play, pause, next, previous };

inline std::string_view trim(std::string_view text)
{
    constexpr auto whitespace = " \t\r\n\f\v";
    const auto first = text.find_first_not_of(whitespace);
    return first == text.npos ? std::string_view{} :
        text.substr(first, text.find_last_not_of(whitespace) - first + 1);
}

inline bool valid_field(std::string_view text)
{
    if (text.size() > field_limit)
        return false;
    for (const unsigned char ch : text) {
        if (ch <= 32 || ch >= 127 || ch == '&' || ch == '=' || ch == ',' || ch == '/')
            return false;
    }
    return true;
}

inline bool valid_settings(const Settings& settings)
{
    return valid_field(settings.uid) && valid_field(settings.computer) &&
        valid_field(settings.music) &&
        (settings.computer.empty() || settings.computer != settings.music);
}

inline std::string subscribe(const Settings& settings)
{
    std::string topics = settings.computer;
    if (!settings.music.empty()) {
        if (!topics.empty())
            topics += ',';
        topics += settings.music;
    }
    return topics.empty() || settings.uid.empty() ? std::string{} :
        "cmd=1&uid=" + settings.uid + "&topic=" + topics + "\r\n";
}

inline Action route(const Settings& settings, std::string_view line)
{
    std::string_view topic, message;
    line = trim(line);
    while (!line.empty()) {
        const auto separator = line.find('&');
        const auto pair = line.substr(0, separator);
        const auto equals = pair.find('=');
        if (equals != pair.npos) {
            const auto key = pair.substr(0, equals);
            const auto value = pair.substr(equals + 1);
            if (key == "topic")
                topic = value.substr(0, value.find('/'));
            else if (key == "msg")
                message = value;
        }
        if (separator == line.npos)
            break;
        line.remove_prefix(separator + 1);
    }
    message = trim(message);
    if (topic.empty() || message.size() < 4 ||
        (message[0] != 'o' && message[0] != 'O') ||
        (message[1] != 'n' && message[1] != 'N') || message[2] != '#')
        return Action::none;
    const auto index = message.substr(3);
    if (topic == settings.computer) {
        if (index == "1") return Action::louder;
        if (index == "2") return Action::quieter;
        if (index == "50") return Action::shutdown;
    }
    if (topic == settings.music) {
        if (index == "1") return Action::play;
        if (index == "2") return Action::pause;
        if (index == "3") return Action::next;
        if (index == "4") return Action::previous;
    }
    return Action::none;
}

class Frames {
public:
    template<class Handler>
    bool feed(std::string_view bytes, Handler handle)
    {
        while (!bytes.empty()) {
            const auto newline = bytes.find('\n');
            const auto part = bytes.substr(0, newline);
            // Bound partial frames so a peer cannot grow the receive buffer indefinitely.
            if (buffer_.size() + part.size() > 64 * 1024)
                return false;
            buffer_.append(part);
            if (newline == bytes.npos)
                break;
            handle(trim(buffer_));
            buffer_.clear();
            bytes.remove_prefix(newline + 1);
        }
        return true;
    }

private:
    std::string buffer_;
};

} // namespace bemfa