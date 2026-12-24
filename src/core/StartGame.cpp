#include "core/StartGame.h"

#include "core/Protocol.h"

namespace crossversion::core {

bool parseStartGameHeader(std::span<const std::uint8_t> payload, StartGameHeader& out) {
    Reader r(payload);
    if (!r.readVarLong(out.eid)) return false;
    if (!r.readUnsignedVarLong(out.rid)) return false;
    if (!r.readVarInt(out.gamemode)) return false;
    if (!r.readVec3(out.pos)) return false;
    if (!r.readVec2(out.rot)) return false;
    return true;
}

std::vector<std::uint8_t> buildStartGame419(StartGameHeader const& header, StartGameInfo const& info) {
    // 1.16 世界高度只有 0..255；BDS 的 -64..319 映射到 0..255 后，玩家 y 也要 +64。
    std::array<std::int32_t, 3> spawn = info.spawn;
    std::array<float, 3>        pos{header.pos[0], header.pos[1], header.pos[2]};
    if (info.yOffset64) {
        spawn[1] += 64;
        pos = {static_cast<float>(spawn[0]) + 0.5F,
               static_cast<float>(spawn[1]) + 1.2F,
               static_cast<float>(spawn[2]) + 0.5F};
    }

    // 1.26 在新玩家 StartGame 里可能先给 fallback(5)，1.16 客户端会当成未知模式；
    // 服务端实际是 survival，先落成 survival，后续 SetPlayerGameType 再纠正。
    std::int32_t gamemode = header.gamemode;
    if (gamemode < 0 || gamemode > 6 || gamemode == 5) gamemode = 0;

    Writer w;
    w.writeVarLong(header.eid);
    w.writeUnsignedVarLong(header.rid);
    w.writeVarInt(gamemode);
    w.writeVec3(pos);
    w.writeVec2(header.rot);

    // LevelSettings (419)
    w.writeVarInt(0);     // seed
    w.writeI16(0);        // spawn biome type
    w.writeString("");    // custom biome name
    w.writeVarInt(0);     // dimension id
    w.writeVarInt(1);     // generator
    w.writeVarInt(gamemode); // level gamemode
    w.writeVarInt(1);     // difficulty
    w.writeBlockPos(419, spawn);
    w.writeBool(true);    // achievements disabled
    w.writeVarInt(0);     // day cycle stop
    w.writeVarInt(0);     // edu edition offers
    w.writeBool(false);   // edu features
    w.writeString("");    // education production id
    w.writeFloat(0.0F);   // rain level
    w.writeFloat(0.0F);   // lightning level
    w.writeBool(false);   // platform locked
    w.writeBool(true);    // multiplayer
    w.writeBool(true);    // lan
    w.writeVarInt(0);     // xbl broadcast
    w.writeVarInt(0);     // platform broadcast
    w.writeBool(true);    // commands enabled
    w.writeBool(false);   // texture packs required
    w.writeUnsignedVarInt(0); // gamerules
    w.writeI32(0);        // experiments (i32LE)
    w.writeBool(false);   // experiments previously toggled
    w.writeBool(false);   // bonus chest
    w.writeBool(false);   // starting with map
    w.writeVarInt(1);     // player permission
    w.writeI32(4);        // chunk tick range
    w.writeBool(false);   // behavior locked
    w.writeBool(false);   // resource locked
    w.writeBool(false);   // from locked world template
    w.writeBool(false);   // msa gamertags only
    w.writeBool(false);   // from world template
    w.writeBool(false);   // world template option locked
    w.writeBool(false);   // only spawning v1 villagers
    w.writeString(info.version); // vanilla version
    w.writeI32(0);        // limited world width
    w.writeI32(0);        // limited world height
    w.writeBool(false);   // nether type
    w.writeBool(false);   // force experimental gameplay

    w.writeString(info.levelId);
    w.writeString(info.levelName);
    w.writeString("");    // premium template
    w.writeBool(false);   // trial
    w.writeVarInt(0);     // authoritative movement mode
    w.writeI64(info.tick); // current tick，必须贴近服务端，否则 AuthInput 被判过期
    w.writeVarInt(0);     // enchantment seed

    w.writeUnsignedVarInt(0); // block properties
    w.writeUnsignedVarInt(0); // item definitions
    w.writeString("");        // multiplayer correlation id
    w.writeBool(false);       // inventories server authoritative

    return w.take();
}

} // namespace crossversion::core