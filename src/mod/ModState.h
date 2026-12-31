#pragma once

// MOD 运行期状态：配置 + 跨版本会话表（key = NetworkIdentifier::getIPAndPort()）。

#include <string>

namespace cvll {

struct ModConfig {
    bool enabled           = true;
    int  minProtocol       = 419; // 1.16.201
    int  maxProtocol       = 2259; // 1.16–1.26.70 全部客户端协议，含高于本机 BDS 1.26.60(2225) 的 2259
    bool gatewayAutoLaunch = true;  // 启用时自动拉起内置网关
    int  gatewayPort       = 19140; // 旧客户端连的端口
    int  upstreamPort      = 0;     // 0 = 自动读取 server.properties 的 server-port
};

[[nodiscard]] ModConfig const& config();
void                           setConfig(ModConfig cfg);

[[nodiscard]] bool inRange(int protocol);

void rememberSession(std::string const& key, int protocol);
[[nodiscard]] bool isSession(std::string const& key);
[[nodiscard]] int  sessionProtocol(std::string const& key); // 0 = 不在表里
void forgetSession(std::string const& key);

} // namespace cvll