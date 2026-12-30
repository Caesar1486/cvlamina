#include "mod/BlockSampler.h"

#include <mutex>
#include <string>
#include <unordered_map>

#include "core/BlockMap.h"
#include "ll/api/service/Bedrock.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/world/level/dimension/DimensionType.h"

namespace cvll {
namespace {

std::mutex                                       gMutex;
std::unordered_map<std::uint32_t, std::uint32_t> gStates;
std::unordered_map<std::uint32_t, std::string>   gNames;

// 读一个真实方块：返回它的网络运行时 id 和名字。
bool sampleBlock(int dimId, int x, int y, int z, std::uint32_t& ridOut, std::string& nameOut) {
    auto level = ll::service::getLevel();
    if (!level) return false;

    auto dimRef = level->getDimension(DimensionType{dimId});
    auto dim    = dimRef.lock();
    if (!dim) return false;

    auto&        source = dim->getBlockSourceFromMainChunkSource();
    Block const& blk    = source.getBlock(BlockPos{x, y, z});

    ridOut  = blk.mSerializationIdHashForNetwork;
    nameOut = blk.getTypeName();
    return true;
}

} // namespace

void resetRuntimeBlocks() {
    std::lock_guard lock(gMutex);
    gStates.clear();
    gNames.clear();
}

std::uint32_t legacyIdForRuntimeId(std::uint32_t rid) {
    std::string name;
    {
        std::lock_guard lock(gMutex);
        auto            it = gNames.find(rid);
        if (it == gNames.end()) return core::kUnknownLegacy;
        name = it->second;
    }
    return core::legacyIdForName(name);
}

std::uint32_t state116ForRuntimeId(std::uint32_t rid) {
    std::lock_guard lock(gMutex);
    auto            it = gStates.find(rid);
    return it == gStates.end() ? core::kState116Fallback : it->second;
}

bool resolveChunkBlock(std::uint32_t rid,
                       std::int32_t  chunkX,
                       std::int32_t  chunkZ,
                       std::uint32_t section,
                       std::uint32_t lx,
                       std::uint32_t ly,
                       std::uint32_t lz,
                       std::uint32_t& stateOut) {
    {
        std::lock_guard lock(gMutex);
        if (auto it = gStates.find(rid); it != gStates.end()) {
            stateOut = it->second;
            return true;
        }
    }

    int wx = chunkX * 16 + static_cast<int>(lx);
    int wz = chunkZ * 16 + static_cast<int>(lz);

    // 1.26 世界 y 从 -64 起，子区块 0 对应 y=-64；老写法还试过 0 基，两个都试。
    for (int base : {-64, 0}) {
        int wy = base + static_cast<int>(section) * 16 + static_cast<int>(ly);

        std::uint32_t sampledRid = 0;
        std::string   name;
        if (!sampleBlock(0, wx, wy, wz, sampledRid, name)) continue;
        if (sampledRid != rid) continue;

        std::uint32_t state = core::state116ForName(name);
        {
            std::lock_guard lock(gMutex);
            gStates[rid] = state;
            gNames[rid]  = name;
        }
        stateOut = state;
        return state != core::kState116Fallback;
    }
    return false;
}

std::uint32_t modernStateForRuntimeId(std::uint32_t rid, int dstVer) {
    std::string name;
    {
        std::lock_guard lock(gMutex);
        auto            it = gNames.find(rid);
        if (it == gNames.end()) return core::kUnknownState;
        name = it->second;
    }
    return core::stateForNameModern(dstVer, name);
}

bool resolveChunkBlockModern(std::uint32_t rid,
                             std::int32_t  chunkX,
                             std::int32_t  chunkZ,
                             std::uint32_t section,
                             std::uint32_t lx,
                             std::uint32_t ly,
                             std::uint32_t lz,
                             int           dstVer,
                             std::uint32_t& stateOut) {
    {
        std::lock_guard lock(gMutex);
        if (auto it = gNames.find(rid); it != gNames.end()) {
            auto state = core::stateForNameModern(dstVer, it->second);
            if (state != core::kUnknownState) {
                stateOut = state;
                return true;
            }
        }
    }

    int wx = chunkX * 16 + static_cast<int>(lx);
    int wz = chunkZ * 16 + static_cast<int>(lz);
    for (int base : {-64, 0}) {
        int wy = base + static_cast<int>(section) * 16 + static_cast<int>(ly);
        std::uint32_t sampledRid = 0;
        std::string   name;
        if (!sampleBlock(0, wx, wy, wz, sampledRid, name)) continue;
        if (sampledRid != rid) continue;
        auto state = core::stateForNameModern(dstVer, name);
        if (state == core::kUnknownState) state = core::fallbackStateModern(dstVer);
        {
            std::lock_guard lock(gMutex);
            gNames[rid] = name;
            gStates[rid] = core::state116ForName(name);
        }
        stateOut = state;
        return true;
    }
    return false;
}

} // namespace cvll