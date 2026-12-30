#include "core/BlockMap.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace cvll::core {
namespace {

#include "core/BlockIds116.inc"
#include "core/LegacyIds.inc"
#include "core/BlockStatesModern.inc"

struct Alias {
    char const* from;
    char const* to;
};

// 1.26 的方块名和 1.16 表里的旧名对不上的，在这里兜。
constexpr Alias kAlias[] = {
    {"grass_block", "grass"},
    {"coarse_dirt", "dirt"},
    {"podzol", "dirt"},
    {"stone_bricks", "stonebrick"},
    {"mossy_stone_bricks", "stonebrick_mossy"},
    {"cracked_stone_bricks", "stonebrick_cracked"},
    {"chiseled_stone_bricks", "stonebrick_carved"},
    {"smooth_stone", "stone"},
    {"smooth_stone_slab", "stone_slab"},
    {"dirt_with_roots", "dirt"},
    {"farmland", "farmland"},
    {"flowing_water", "water"},
    {"flowing_lava", "lava"},
    {"lit_furnace", "furnace"},
    {"red_nether_brick", "red_nether_brick"},
    {"nether_bricks", "nether_brick"},
    {"end_stone_bricks", "end_brick"},
    {"chiseled_quartz_block", "quartz_block"},
    {"quartz_pillar", "quartz_block"},
    {"brown_mushroom_block", "brown_mushroom_block"},
    {"red_mushroom_block", "red_mushroom_block"},
    {"mushroom_stem", "mushroom_stem"},
};

constexpr std::size_t kBlockCount  = sizeof(kBlockIds116) / sizeof(kBlockIds116[0]);
constexpr std::size_t kLegacyCount = sizeof(kLegacyIds) / sizeof(kLegacyIds[0]);

std::uint32_t lookup(std::string const& key) {
    auto it = std::lower_bound(kBlockIds116, kBlockIds116 + kBlockCount, key,
                               [](NameId const& row, std::string const& k) { return std::string_view(row.name) < k; });
    if (it != kBlockIds116 + kBlockCount && key == it->name) return it->id;
    return kState116Fallback;
}

std::uint32_t lookupLegacy(std::string const& key) {
    auto it = std::lower_bound(kLegacyIds, kLegacyIds + kLegacyCount, key,
                               [](NameId const& row, std::string const& k) { return std::string_view(row.name) < k; });
    if (it != kLegacyIds + kLegacyCount && key == it->name) return it->id;
    return kUnknownLegacy;
}

} // namespace

std::uint32_t legacyIdForName(std::string_view name) {
    auto pos = name.rfind(':');
    if (pos != std::string_view::npos) name = name.substr(pos + 1);
    std::string key;
    key.reserve(name.size());
    for (char c : name) key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return lookupLegacy(key);
}

std::uint32_t state116ForName(std::string_view name) {
    auto pos = name.rfind(':');
    if (pos != std::string_view::npos) name = name.substr(pos + 1);
    std::string key;
    key.reserve(name.size());
    for (char c : name) key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    for (auto const& a : kAlias)
        if (key == a.from) {
            key = a.to;
            break;
        }
    return lookup(key);
}

bool isKnownState116(std::uint32_t state) {
    for (std::size_t i = 0; i < kBlockCount; ++i)
        if (kBlockIds116[i].id == state) return true;
    return false;
}

namespace {

int modernTableIndex(int protocol) {
    int found = -1;
    for (std::size_t i = 0; i < kVersionCount; ++i)
        if (kVersions[i] <= protocol) found = static_cast<int>(i);
    return found;
}

std::uint32_t modernLookupRaw(int idx, std::string const& key) {
    auto it = std::lower_bound(kNames, kNames + kNameCount, key,
                               [](char const* row, std::string const& k) { return std::string_view(row) < k; });
    if (it == kNames + kNameCount || key != *it) return kUnknownState;
    auto const pos = static_cast<std::size_t>(it - kNames);
    return kTables[idx][pos];
}

std::string normalisedName(std::string_view name) {
    auto pos = name.rfind(':');
    if (pos != std::string_view::npos) name = name.substr(pos + 1);
    std::string key;
    key.reserve(name.size());
    for (char c : name) key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return key;
}

} // namespace

std::uint32_t stateForNameModern(int protocol, std::string_view name) {
    int idx = modernTableIndex(protocol);
    if (idx < 0) return kUnknownState;
    std::string key = normalisedName(name);
    auto state = modernLookupRaw(idx, key);
    if (state != kUnknownState) return state;
    for (auto const& a : kAlias)
        if (key == a.from) return modernLookupRaw(idx, a.to);
    return kUnknownState;
}

std::uint32_t fallbackStateModern(int protocol) {
    for (char const* n : {"stone", "deepslate", "cobblestone"}) {
        auto s = stateForNameModern(protocol, n);
        if (s != kUnknownState) return s;
    }
    return 0;
}

} // namespace cvll::core
