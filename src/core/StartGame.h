#pragma once

// StartGame 降级：把服务端（1.26，协议 2225）的 StartGame 头部 + 现场信息，
// 合成 1.16.201（协议 419/422）能吃的 StartGame。
// 419 起 StartGame 不再带方块调色板，客户端用运行时哈希自己认方块。

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace cvll::core {

struct StartGameHeader {
    std::int64_t        eid      = 0;
    std::uint64_t       rid      = 0;
    std::int32_t        gamemode = 0;
    std::array<float, 3> pos{};
    std::array<float, 2> rot{};
};

struct StartGameInfo {
    // 服务端真实 spawn（方块坐标）；1.16 世界高度只有 0..255，
    // yOffset64 时这里会 +64 再发给客户端。
    std::array<std::int32_t, 3> spawn{0, 64, 0};
    std::string                version{"1.16.201"};
    std::string                levelId{"Bedrock level"};
    std::string                levelName{"Endstone Server"};
    std::int64_t               tick = 0;
    bool                       yOffset64 = true; // 1.16 / 1.17
};

[[nodiscard]] bool parseStartGameHeader(std::span<const std::uint8_t> payload, StartGameHeader& out);

[[nodiscard]] std::vector<std::uint8_t> buildStartGame419(StartGameHeader const& header,
                                                          StartGameInfo const&  info);

// 428 起（1.16.210+）StartGame 的布局；按目标协议逐版本写字段。
// 428–431 用于 1.16.210 / 1.16.220；更高版本字段也一并支持，供后续地形翻译补齐后使用。
[[nodiscard]] std::vector<std::uint8_t> buildStartGameModern(StartGameHeader const& header,
                                                             StartGameInfo const&  info,
                                                             int                   dstVer);

// 协议号 -> 客户端版本字符串（只列已知版本，未知返回空串）。
[[nodiscard]] std::string clientVersionForProtocol(int protocol);

} // namespace cvll::core