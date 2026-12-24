#pragma once

// 内置网关：和 endstone 版一样，启用时在 gateway_listen_port（默认 19140）拉起
// crossversion-raknet-gateway。首次会从 GitHub Release 下载网关源码并 npm install
// 到 mods/CrossVersion/gateway/，之后直接复用。机器上没有 Node.js 时只记一条日志，
// 旧客户端需要自己手动起网关。

#include <filesystem>
#include <functional>
#include <string>

namespace crossversion {

// 异步执行：下载/安装可能要一两分钟，不阻塞服务端启动。失败只写日志。
void startGateway(std::filesystem::path const& gatewayDir, std::function<void(std::string const&)> log);

// 结束由本 mod 拉起的 node 进程（如果还在跑）。
void stopGateway();

} // namespace crossversion