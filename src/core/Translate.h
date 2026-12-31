#pragma once

// 1.26（2225/2259）→ 1.16.201（419/422）包翻译。
// 每个包按字节直译：读 1.26 的字段顺序，写 1.16 的字段顺序。
// 2259 字段（Text queue / PlaySound Attach / AddPlayer 骑乘 / NetworkSettings SCTP）已兼容；
// 当前构建仍绑定 LeviLamina 26.60.14 / BDS 1.26.60（2225），等上游支持 1.26.70+ 后直接切 kSrcVer。
// 没有 schema 的包返回 nullopt，由上层决定直通或丢弃。

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "core/StartGame.h"

namespace cvll::core {

#ifndef CVLL_SRC_PROTOCOL
#    define CVLL_SRC_PROTOCOL 2225
#endif

inline constexpr int kSrcVer = CVLL_SRC_PROTOCOL; // 服务端协议号，默认 BDS 1.26.60（2225）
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

    // 440–817 现代目标：按目标协议查 state id；返回 kUnknownState 时交给 resolveBlockFor 采样后重查。
    std::function<std::uint32_t(int dstVer, std::uint32_t rid)> mapBlockStateFor;
    std::function<bool(int dstVer,
                       std::uint32_t rid,
                       std::int32_t  chunkX,
                       std::int32_t  chunkZ,
                       std::uint32_t section,
                       std::uint32_t lx,
                       std::uint32_t ly,
                       std::uint32_t lz,
                       std::uint32_t& stateOut)> resolveBlockFor;
};

[[nodiscard]] std::optional<std::vector<std::uint8_t>> translatePacket(std::string_view        name,
                                                                      std::span<const std::uint8_t> payload,
                                                                      int                         srcVer,
                                                                      int                         dstVer,
                                                                      TranslateCtx const&         ctx);

// 1.26 服务端包 id（BDS 2225）
[[nodiscard]] int         serverPacketId(std::string_view name);
[[nodiscard]] const char* packetNameById(int id);

} // namespace cvll::core