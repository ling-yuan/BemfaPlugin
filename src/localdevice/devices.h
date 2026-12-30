#pragma once

#include "computer/computer.h"
#include "lxmusic/lxmusic.h"

namespace bemfa {

enum class Action;

class Devices {
public:
    void cancel() { computer_.cancel(); }
    void pump() { computer_.pump(); }
    void run(Action action)
    {
        if (!computer_.run(action))
            music_.run(action);
    }

private:
    ComputerDevice computer_;
    LxMusicDevice music_;
};

} // namespace bemfa