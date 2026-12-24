#pragma once

// 1.26（2225）→ 1.16.201（419/422）包翻译。
// 每个包按字节直译：读 1.26 的字段顺序，写 1.16 的字段顺序。
// 没有 schema 的包返回 nullopt，由上层决定直通或丢弃。

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "core/StartGame.h"

namespace crossversion::core {

inline constexpr int kSrcVer = 2225; // BDS 1.26.60
inline constexpr int kDstVer = 419;  // 1.16.201

struct TranslateCtx {
    StartGameInfo startGame;

    // UpdateBlock：1.26 方块运行时哈希 -> 1.16 的 block state（空则原样保留）
    std::function<std::uint32_t(std::uint32_t)> mapBlockState;
    // AddItemEntity：1.26 物品网络ID -> 1.16 数字ID
    std::function<std::uint32_t(std::uint32_t)> mapItemId;
    // LevelChunk：调色板里遇到查不到的 rid 时，按首个出现位置向服务端采样（区块坐标 + 子区块内坐标）
    std::function<bool(std::uint32_t rid,
                       std::int32_t  chunkX,
                       std::int32_t  chunkZ,
                       std::uint32_t section,
                       std::uint32_t lx,
                       std::uint32_t ly,
                       std::uint32_t lz,
                       std::uint32_t& stateOut)> resolveBlock;
};

[[nodiscard]] std::optional<std::vector<std::uint8_t>> translatePacket(std::string_view        name,
                                                                      std::span<const std::uint8_t> payload,
                                                                      int                         srcVer,
                                                                      int                         dstVer,
                                                                      TranslateCtx const&         ctx);

// 1.26 服务端包 id（BDS 2225）
[[nodiscard]] int         serverPacketId(std::string_view name);
[[nodiscard]] const char* packetNameById(int id);

} // namespace crossversion::core