#pragma once

// MOD 运行期状态：配置 + 跨版本会话表（key = NetworkIdentifier::getIPAndPort()）。

#include <string>

namespace crossversion {

struct ModConfig {
    bool enabled     = true;
    int  minProtocol = 419; // 1.16.201
    int  maxProtocol = 431;
};

[[nodiscard]] ModConfig const& config();
void                           setConfig(ModConfig cfg);

[[nodiscard]] bool inRange(int protocol);

void rememberSession(std::string const& key, int protocol);
[[nodiscard]] bool isSession(std::string const& key);
[[nodiscard]] int  sessionProtocol(std::string const& key); // 0 = 不在表里
void forgetSession(std::string const& key);

} // namespace crossversion