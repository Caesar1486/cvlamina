#pragma once

#include <string>

#include "ll/api/mod/NativeMod.h"

namespace crossversion {

class CrossVersionMod {

public:
    static CrossVersionMod& getInstance();

    CrossVersionMod() : mSelf(*ll::mod::NativeMod::current()) {}

    [[nodiscard]] ll::mod::NativeMod& getSelf() const { return mSelf; }

    bool load();
    bool enable();
    bool disable();

private:
    ll::mod::NativeMod& mSelf;
};

} // namespace crossversion
