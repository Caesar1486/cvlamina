#pragma once

#include <string>

#include "ll/api/mod/NativeMod.h"

namespace cvlamina {

class CVLaminaMod {

public:
    static CVLaminaMod& getInstance();

    CVLaminaMod() : mSelf(*ll::mod::NativeMod::current()) {}

    [[nodiscard]] ll::mod::NativeMod& getSelf() const { return mSelf; }

    bool load();
    bool enable();
    bool disable();

private:
    ll::mod::NativeMod& mSelf;
};

} // namespace cvlamina
