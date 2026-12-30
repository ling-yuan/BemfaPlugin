#include "../src/bemfa/protocol.h"

#include <iostream>
#include <vector>

int main()
{
    using bemfa::Action;
    const bemfa::Settings settings{"test-uid", "pc009", "player009"};
    if (!bemfa::valid_settings(settings) ||
        bemfa::valid_settings({"x\r\nping", "pc009", "player009"}) ||
        bemfa::valid_settings({"uid", "same009", "same009"}) ||
        bemfa::valid_settings({"uid", "comma,topic", ""}) ||
        bemfa::subscribe(settings) != "cmd=1&uid=test-uid&topic=pc009,player009\r\n" ||
        bemfa::subscribe({"uid", "", "player009"}) != "cmd=1&uid=uid&topic=player009\r\n" ||
        !bemfa::subscribe({"", "pc009", ""}).empty()) {
        std::cerr << "Settings or subscription mismatch\n";
        return 1;
    }

    bemfa::Frames frames;
    std::vector<Action> received;
    const auto handle = [&](std::string_view line) { received.push_back(bemfa::route(settings, line)); };
    if (!frames.feed("cmd=1&res=1\ncmd=2&topic=pc009/set&msg= O", handle) ||
        received != std::vector{Action::none} ||
        !frames.feed("N#1\r", handle) || received.size() != 1 ||
        !frames.feed("\ntopic=pc009&msg=on#2\ntopic=pc009&msg=on#50\r\n"
                     "topic=player009/app&msg=on#1\ntopic=player009&msg=on#2\n"
                     "topic=player009&msg=on#3\ntopic=player009&msg=on#4\n"
                     "topic=unknown009&msg=on#50\ntopic=pc009&msg=on#1#2\n", handle) ||
        received != std::vector{Action::none, Action::louder, Action::quieter, Action::shutdown,
                                Action::play, Action::pause, Action::next, Action::previous,
                                Action::none, Action::none} ||
        frames.feed(std::string(65537, 'a'), handle)) {
        std::cerr << "Framing or routing mismatch\n";
        return 1;
    }
    std::cout << "Protocol tests passed\n";
}