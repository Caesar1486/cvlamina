#include "core/StartGame.h"

#include "core/Protocol.h"

namespace cvll::core {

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


std::string clientVersionForProtocol(int protocol) {
    switch (protocol) {
        case 419: return "1.16.100";
        case 422: return "1.16.201";
        case 428: return "1.16.210";
        case 431: return "1.16.220";
        case 440: return "1.17.0";
        case 448: return "1.17.10";
        case 465: return "1.17.30";
        case 471: return "1.17.40";
        case 475: return "1.18.0";
        case 503: return "1.18.30";
        case 527: return "1.19.1";
        case 589: return "1.19.80";
        case 671: return "1.20.60";
        case 685: return "1.21.0";
        case 776: return "1.21.60";
        case 827: return "1.21.100";
        case 860: return "1.21.124";
        case 898: return "1.21.130";
        case 924: return "1.26.0";
        case 1001: return "1.26.30";
        case 2168: return "1.26.40";
        case 2193: return "1.26.51";
        case 2225: return "1.26.60";
        case 2259: return "1.26.70";
        default: return {};
    }
}

std::vector<std::uint8_t> buildStartGameModern(StartGameHeader const& header, StartGameInfo const& info, int dstVer) {
    int const ver = dstVer;
    auto [sx, sy, sz] = info.spawn;
    std::array<float, 3> pos = header.pos;
    if (ver < 475) {
        sy += 64;
        pos = {static_cast<float>(sx) + 0.5F, static_cast<float>(sy) + 1.2F, static_cast<float>(sz) + 0.5F};
    } else if (pos[1] < -256.0F || pos[1] > 512.0F) {
        pos = {static_cast<float>(sx) + 0.5F, static_cast<float>(sy) + 0.2F, static_cast<float>(sz) + 0.5F};
    }
    std::int32_t gamemode = header.gamemode;
    if (gamemode < 0 || gamemode > 6 || gamemode == 5) gamemode = 0;

    std::string version = info.version.empty() ? clientVersionForProtocol(ver) : info.version;
    if (version.empty()) version = "1.16.201";

    Writer w;
    w.writeVarLong(header.eid);
    w.writeUnsignedVarLong(header.rid);
    w.writeVarInt(gamemode);
    w.writeVec3(pos);
    w.writeVec2(header.rot);

    // ---- LevelSettings ----
    if (ver >= 503) w.writeI64(0); else w.writeVarInt(0); // seed
    w.writeI16(0);        // spawn biome type
    w.writeString("");    // custom biome name
    w.writeVarInt(0);     // dimension id
    w.writeVarInt(1);     // generator
    w.writeVarInt(gamemode); // level gamemode
    if (ver >= 671) w.writeBool(false); // hardcore
    w.writeVarInt(1);     // difficulty
    w.writeBlockPos(ver, {sx, sy, sz});
    w.writeBool(true);    // achievements disabled
    if (ver >= 534) {
        if (ver >= 671) w.writeVarInt(0); else w.writeBool(false); // editor world type
        if (ver >= 582) {
            w.writeBool(false); // created in editor
            w.writeBool(false); // exported from editor
        }
        if (ver >= 2225) w.writeByte(0); // editor_level_migration_version
    }
    w.writeVarInt(0);     // day cycle stop
    w.writeVarInt(0);     // edu edition offers
    w.writeBool(false);   // edu features
    w.writeString("");    // education production id
    w.writeFloat(0.0F); w.writeFloat(0.0F); // rain / lightning
    w.writeBool(false);   // platform locked
    w.writeBool(true);    // multiplayer
    w.writeBool(true);    // lan
    w.writeVarInt(0); w.writeVarInt(0); // xbl / platform broadcast
    w.writeBool(true);    // commands
    w.writeBool(false);   // texture packs required
    w.writeUnsignedVarInt(0); // gamerules
    w.writeI32(0);        // experiments (i32LE)
    w.writeBool(false);   // experiments previously toggled
    w.writeBool(false);   // bonus chest
    w.writeBool(false);   // starting with map
    w.writeVarInt(1);     // player permission
    w.writeI32(4);        // chunk tick range
    w.writeBool(false); w.writeBool(false); // behavior / resource locked
    w.writeBool(false); w.writeBool(false); w.writeBool(false); w.writeBool(false); // templates / msa
    w.writeBool(false);   // only spawning v1 villagers
    if (ver >= 544) { w.writeBool(false); w.writeBool(false); } // personas / custom skins
    if (ver >= 567) w.writeBool(false); // emote chat muted
    w.writeString(version);
    w.writeI32(0); w.writeI32(0); // limited world width / height
    w.writeBool(false);   // nether type
    if (ver >= 465) { w.writeString(""); w.writeString(""); } // edu shared uri button / link
    w.writeBool(false);   // force experimental gameplay
    if (ver >= 544) {
        w.writeByte(0);   // chat restriction level
        w.writeBool(false); // disabling player interactions
    }
    if (ver >= 685 && ver < 924) {
        w.writeString(""); w.writeString(""); w.writeString(""); // serverId / worldId / scenarioId
        if (ver >= 818) w.writeString(""); // owner_identifier
    }
    if (ver >= 1001) {
        w.writeVarInt(0); // server_editor_connection_policy
        w.writeBool(false); // allow_anonymous_block_drops_in_editor_worlds
    }

    // ---- tail ----
    w.writeString(info.levelId);
    w.writeString(info.levelName);
    w.writeString("");    // premium template
    w.writeBool(false);   // trial
    if (ver < 818) w.writeVarInt(0); // authoritative movement mode
    w.writeVarInt(0);     // rewind history size
    w.writeBool(false);   // server authoritative block breaking
    w.writeI64(info.tick);
    w.writeVarInt(0);     // enchantment seed
    w.writeUnsignedVarInt(0); // block properties
    if (ver < 776) w.writeUnsignedVarInt(0); // itemstates
    w.writeString("");    // multiplayer correlation id
    w.writeBool(false);   // inventories server authoritative
    if (ver >= 440) w.writeString(""); // server engine
    if (ver >= 527) {
        static constexpr std::uint8_t kNbt[] = {0x0A, 0x00, 0x00};
        w.writeBytes(kNbt); // empty player property NBT compound
        w.writeI64(0);      // block registry checksum
        static constexpr std::uint8_t kZeroUuid[16] = {};
        w.writeBytes(kZeroUuid); // world template id
    } else if (ver >= 475) {
        w.writeI64(0);      // block registry checksum
    }
    if (ver >= 544) w.writeBool(false); // client side generation enabled
    if (ver >= 582) w.writeBool(false); // block network ids hashed
    if (ver >= 589) w.writeBool(false); // server_controlled_sound
    if (ver >= 827 && ver <= 860) w.writeBool(false); // tick_death_systems
    if (ver == 1001) w.writeBool(false); // is_chat_logging
    if (ver >= 924) {
        w.writeBool(false); // has_server_join_info
        w.writeString(""); w.writeString(""); w.writeString(""); w.writeString("");
    }
    return w.take();
}

} // namespace cvll::core