#pragma once

namespace bemfa {

enum class Action;

class LxMusicDevice {
public:
    void run(Action action) const;
};

} // namespace bemfa