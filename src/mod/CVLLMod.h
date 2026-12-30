#pragma once

#include <string>

#include "ll/api/mod/NativeMod.h"

namespace cvll {

class CVLLMod {

public:
    static CVLLMod& getInstance();

    CVLLMod() : mSelf(*ll::mod::NativeMod::current()) {}

    [[nodiscard]] ll::mod::NativeMod& getSelf() const { return mSelf; }

    bool load();
    bool enable();
    bool disable();

private:
    ll::mod::NativeMod& mSelf;
};

} // namespace cvll
