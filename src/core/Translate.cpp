#include "core/Translate.h"

#include "core/BlockMap.h"
#include "core/Protocol.h"
#include "core/Subchunk.h"

namespace cvll::core {
namespace {

using Bytes = std::vector<std::uint8_t>;

// ---------- 小工具 ----------

bool readBlockPos(Reader& r, int ver, std::array<std::int32_t, 3>& out) { return r.readBlockPos(ver, out); }

// ---------- NBT 跳过（只为了把整段原始字节带回） ----------

bool nbtBody(Reader& r, std::uint8_t tag, int depth) {
    if (depth > 64) return false;
    switch (tag) {
        case 1: return r.skip(1);
        case 2: return r.skip(2);
        case 3: return r.skip(4);
        case 4: return r.skip(8);
        case 5: return r.skip(4);
        case 6: return r.skip(8);
        case 7:
        case 8: {
            std::uint32_t n = 0;
            return r.readUnsignedVarInt(n) && r.skip(n);
        }
        case 9: {
            std::uint8_t sub = 0;
            std::uint32_t n = 0;
            if (!r.readByte(sub) || !r.readUnsignedVarInt(n)) return false;
            for (std::uint32_t i = 0; i < n; ++i)
                if (!nbtBody(r, sub, depth + 1)) return false;
            return true;
        }
        case 10: {
            for (;;) {
                std::uint8_t sub = 0;
                if (!r.readByte(sub)) return false;
                if (sub == 0) return true;
                std::uint32_t n = 0;
                if (!r.readUnsignedVarInt(n) || !r.skip(n)) return false;
                if (!nbtBody(r, sub, depth + 1)) return false;
            }
        }
        case 11: {
            std::uint32_t n = 0;
            return r.readUnsignedVarInt(n) && r.skip(static_cast<std::size_t>(n) * 4);
        }
        case 12: {
            std::uint32_t n = 0;
            return r.readUnsignedVarInt(n) && r.skip(static_cast<std::size_t>(n) * 8);
        }
        default: return false;
    }
}

bool readNbtRaw(Reader& r, std::span<const std::uint8_t>& out) {
    auto start = r.offset();
    std::uint8_t tag = 0;
    if (!r.readByte(tag)) return false;
    if (tag != 0) {
        std::uint32_t n = 0;
        if (!r.readUnsignedVarInt(n) || !r.skip(n)) return false;
        if (!nbtBody(r, tag, 0)) return false;
    }
    out = r.range(start, r.offset());
    return true;
}

// ---------- EntityData ----------

struct MetaRow {
    std::uint32_t              key = 0, type = 0;
    std::uint8_t               legacy = 0;
    std::int64_t               i = 0;
    float                      f = 0.0F;
    std::string                s;
    std::span<const std::uint8_t> raw;
    std::array<std::int32_t, 3> bp{};
    std::array<float, 3>       v{};
};

bool metaDecode(Reader& r, int srcVer, std::vector<MetaRow>& out) {
    std::uint32_t n = 0;
    if (!r.readUnsignedVarInt(n)) return false;
    out.reserve(n);
    for (std::uint32_t idx = 0; idx < n; ++idx) {
        MetaRow row;
        if (!r.readUnsignedVarInt(row.key) || !r.readUnsignedVarInt(row.type)) return false;
        if (srcVer >= 2168 && !r.readByte(row.legacy)) return false;
        switch (row.type) {
            case 0: {
                std::uint8_t b = 0;
                if (!r.readByte(b)) return false;
                row.i = static_cast<std::int8_t>(b);
                break;
            }
            case 1: {
                std::int16_t v = 0;
                if (!r.readI16(v)) return false;
                row.i = v;
                break;
            }
            case 2: {
                std::int32_t v = 0;
                if (!r.readVarInt(v)) return false;
                row.i = v;
                break;
            }
            case 3:
                if (!r.readFloat(row.f)) return false;
                break;
            case 4:
                if (!r.readString(row.s)) return false;
                break;
            case 5:
                if (!readNbtRaw(r, row.raw)) return false;
                break;
            case 6: {
                std::array<std::int32_t, 3> bp{};
                if (!r.readBlockPos(srcVer, bp)) return false;
                row.bp = bp;
                break;
            }
            case 7: {
                std::int64_t v = 0;
                if (!r.readVarLong(v)) return false;
                row.i = v;
                break;
            }
            case 8:
                if (!r.readVec3(row.v)) return false;
                break;
            default: return false;
        }
        out.push_back(std::move(row));
    }
    return true;
}

void metaEncode(Writer& w, int dstVer, std::vector<MetaRow> const& rows) {
    std::vector<MetaRow const*> kept;
    for (auto const& row : rows)
        if (row.type <= 8) kept.push_back(&row);
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(kept.size()));
    for (auto const* p : kept) {
        auto const& row = *p;
        w.writeUnsignedVarInt(row.key);
        w.writeUnsignedVarInt(row.type);
        if (dstVer >= 2168) w.writeByte(row.legacy);
        switch (row.type) {
            case 0: w.writeByte(static_cast<std::uint8_t>(static_cast<std::int8_t>(row.i))); break;
            case 1: w.writeI16(static_cast<std::int16_t>(row.i)); break;
            case 2: w.writeVarInt(static_cast<std::int32_t>(row.i)); break;
            case 3: w.writeFloat(row.f); break;
            case 4: w.writeString(row.s); break;
            case 5: w.writeBytes(row.raw); break;
            case 6: w.writeBlockPos(dstVer, row.bp); break;
            case 7: w.writeVarLong(row.i); break;
            case 8: w.writeVec3(row.v); break;
            default: break;
        }
    }
}

// ---------- 各包：读 1.26 字段，写 1.16 字段 ----------

bool xPlayStatus(Reader& r, Writer& w, int, int) {
    std::int32_t status = 0;
    if (!r.readI32(status)) return false;
    w.writeI32(status);
    return true;
}

bool xDisconnect(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::int32_t reason = 0;
    bool         hide = false;
    std::string  msg, filtered;
    if (srcVer >= 622) {
        if (!r.readVarInt(reason) || !r.readBool(hide)) return false;
        if (!hide) {
            if (!r.readString(msg)) return false;
            if (srcVer >= 712 && !r.readString(filtered)) return false;
        }
    } else {
        if (!r.readBool(hide) || !r.readString(msg)) return false;
    }
    if (msg.empty()) msg = "Disconnected (reason " + std::to_string(reason) + ")";
    if (dstVer >= 622) {
        w.writeVarInt(reason);
        w.writeBool(hide);
        if (!hide) {
            w.writeString(msg);
            if (dstVer >= 712) w.writeString(filtered);
        }
    } else {
        w.writeBool(hide);
        w.writeString(msg);
    }
    return true;
}

int textGroup(int type) {
    switch (type) {
        case 0: case 5: case 6: case 9: case 10: case 11: return 0;
        case 1: case 7: case 8: return 1;
        case 2: case 3: case 4: return 2;
        default: return -1;
    }
}

void writeTextLabels(Writer& w, int group) {
    if (group == 1) { w.writeString("chat"); w.writeString("whisper"); w.writeString("announcement"); }
    else if (group == 2) { w.writeString("translate"); w.writeString("popup"); w.writeString("jukeboxPopup"); }
    else {
        w.writeString("raw"); w.writeString("tip"); w.writeString("systemMessage");
        w.writeString("textObjectWhisper"); w.writeString("textObjectAnnouncement"); w.writeString("textObject");
    }
}

bool xText(Reader& r, Writer& w, int srcVer, int dstVer) {
    bool         needs = false;
    std::uint8_t cat = 0, t = 0;
    if (srcVer >= 898) {
        if (!r.readBool(needs) || !r.readByte(cat)) return false;
        if (cat > 2) return false;
        if (srcVer < 924) {
            int n = cat == 0 ? 6 : 3;
            for (int i = 0; i < n; ++i) {
                std::string label;
                if (!r.readString(label)) return false;
            }
        }
        if (!r.readByte(t)) return false;
    } else if (srcVer >= 685) {
        if (!r.readByte(t) || !r.readBool(needs)) return false;
        cat = static_cast<std::uint8_t>(textGroup(t) < 0 ? 0 : textGroup(t));
    } else {
        if (!r.readByte(t) || !r.readBool(needs)) return false;
        cat = static_cast<std::uint8_t>(textGroup(t) < 0 ? 0 : textGroup(t));
    }
    std::string src, msg, xuid, platform, filtered;
    std::vector<std::string> params;
    bool hasSource = (t == 1 || t == 7 || t == 8);
    bool hasMsg    = (t == 0 || t == 5 || t == 6 || t == 1 || t == 7 || t == 8 || t == 9 || t == 10 || t == 11);
    bool hasParams = (t == 2 || t == 3 || t == 4);
    bool queue = false;
    if (hasMsg) {
        if (hasSource && !r.readString(src)) return false;
        if (!r.readString(msg)) return false;
    } else if (hasParams) {
        std::uint32_t n = 0;
        if (!r.readString(msg) || !r.readUnsignedVarInt(n)) return false;
        params.resize(n);
        for (auto& p : params)
            if (!r.readString(p)) return false;
        if (srcVer >= 2259 && !r.readBool(queue)) return false;
    } else {
        return false;
    }
    if (!r.readString(xuid) || !r.readString(platform)) return false;
    if (srcVer >= 898) {
        bool hasFiltered = false;
        if (!r.readBool(hasFiltered)) return false;
        if (hasFiltered && !r.readString(filtered)) return false;
    } else if (srcVer >= 685) {
        if (!r.readString(filtered)) return false;
    }

    if (dstVer >= 898) {
        int group = textGroup(t);
        if (group < 0) return false;
        w.writeBool(needs);
        w.writeByte(static_cast<std::uint8_t>(group));
        if (dstVer < 924) writeTextLabels(w, group);
        w.writeByte(t);
    } else if (dstVer >= 685) {
        if (t == 11) t = 10;
        w.writeByte(t);
        w.writeBool(needs);
    } else {
        if (t == 11) t = 10;
        w.writeByte(t);
        w.writeBool(needs);
    }
    if (hasSource) w.writeString(src);
    w.writeString(msg);
    if (hasParams) {
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(params.size()));
        for (auto const& p : params) w.writeString(p);
        if (dstVer >= 2259) w.writeBool(queue);
    }
    w.writeString(xuid);
    w.writeString(platform);
    if (dstVer >= 898) {
        w.writeBool(!filtered.empty());
        if (!filtered.empty()) w.writeString(filtered);
    } else if (dstVer >= 685) {
        w.writeString(filtered);
    }
    return true;
}

bool xVarInt1(Reader& r, Writer& w, int, int) {
    std::int32_t v = 0;
    if (!r.readVarInt(v)) return false;
    w.writeVarInt(v);
    return true;
}

bool xUVarInt1(Reader& r, Writer& w, int, int) {
    std::uint32_t v = 0;
    if (!r.readUnsignedVarInt(v)) return false;
    w.writeUnsignedVarInt(v);
    return true;
}

bool xBool1(Reader& r, Writer& w, int, int) {
    bool v = false;
    if (!r.readBool(v)) return false;
    w.writeBool(v);
    return true;
}

bool xLevelEvent(Reader& r, Writer& w, int, int) {
    std::int32_t event = 0, data = 0;
    std::array<float, 3> pos{};
    if (!r.readVarInt(event) || !r.readVec3(pos) || !r.readVarInt(data)) return false;
    w.writeVarInt(event);
    w.writeVec3(pos);
    w.writeVarInt(data);
    return true;
}

bool xPlaySound(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::string sound;
    std::array<std::int32_t, 3> pos{};
    float volume = 0.0F, pitch = 0.0F;
    if (!r.readString(sound) || !readBlockPos(r, srcVer, pos) || !r.readFloat(volume) || !r.readFloat(pitch))
        return false;

    std::uint32_t loopUnsigned = 0;
    std::int32_t  loop = 0;
    bool         bypass = false, hasHandle = false, hasPlayback = false, hasDelay = false, hasAttach = false;
    std::int64_t handle = 0;
    float        playback = 0.0F, delay = 0.0F;
    std::uint64_t attach = 0;
    if (srcVer >= 975) {
        if (srcVer >= 2168 && srcVer < 2193) {
            if (!r.readUnsignedVarInt(loopUnsigned)) return false;
            loop = static_cast<std::int32_t>(loopUnsigned);
        } else if (srcVer >= 2193) {
            if (!r.readVarInt(loop) || !r.readBool(bypass)) return false;
        }
        if (!r.readBool(hasHandle)) return false;
        if (hasHandle && !r.readI64(handle)) return false;
        if (srcVer >= 2193) {
            if (!r.readBool(hasPlayback)) return false;
            if (hasPlayback && !r.readFloat(playback)) return false;
        }
        if (srcVer >= 2259) {
            if (!r.readBool(hasDelay)) return false;
            if (hasDelay && !r.readFloat(delay)) return false;
            if (!r.readBool(hasAttach)) return false;
            if (hasAttach && !r.readUnsignedVarLong(attach)) return false;
        }
    }

    w.writeString(sound);
    w.writeBlockPos(dstVer, pos);
    w.writeFloat(volume);
    w.writeFloat(pitch);
    if (dstVer >= 975) {
        if (dstVer >= 2168 && dstVer < 2193) {
            w.writeUnsignedVarInt(static_cast<std::uint32_t>(loop));
        } else if (dstVer >= 2193) {
            w.writeVarInt(loop);
            w.writeBool(bypass);
        }
        w.writeBool(hasHandle);
        if (hasHandle) w.writeI64(handle);
        if (dstVer >= 2193) {
            w.writeBool(hasPlayback);
            if (hasPlayback) w.writeFloat(playback);
        }
        if (dstVer >= 2259) {
            w.writeBool(hasDelay);
            if (hasDelay) w.writeFloat(delay);
            w.writeBool(hasAttach);
            if (hasAttach) w.writeUnsignedVarLong(attach);
        }
    }
    return true;
}

bool xRespawn(Reader& r, Writer& w, int srcVer, int dstVer) {
    (void)dstVer;
    std::array<float, 3> pos{};
    std::uint8_t         state = 0;
    if (!r.readVec3(pos)) return false;
    if (srcVer >= 388 && !r.readByte(state)) return false;
    w.writeVec3(pos);
    if (dstVer >= 388) w.writeByte(state);
    return true;
}

bool xContainerClose(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::uint8_t id = 0, windowType = 0xFF;
    bool         server = false;
    if (!r.readByte(id)) return false;
    if (srcVer >= 685 && !r.readByte(windowType)) return false;
    if (srcVer >= 407 && !r.readBool(server)) return false;
    w.writeByte(id);
    if (dstVer >= 685) w.writeByte(windowType);
    if (dstVer >= 407) w.writeBool(server);
    return true;
}

bool xSetSpawnPosition(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::int32_t type = 0, dim = 0;
    std::array<std::int32_t, 3> pos{}, spawnPos{};
    if (!r.readVarInt(type) || !readBlockPos(r, srcVer, pos)) return false;
    if (srcVer >= 407) {
        if (!r.readVarInt(dim) || !readBlockPos(r, srcVer, spawnPos)) return false;
    }
    w.writeVarInt(type);
    w.writeBlockPos(dstVer, pos);
    if (dstVer >= 407) {
        w.writeVarInt(dim);
        w.writeBlockPos(dstVer, spawnPos);
    } else {
        w.writeBool(false);
    }
    return true;
}

bool xMovePlayer(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::uint64_t rid = 0, riding = 0, tick = 0;
    std::array<float, 3> pos{}, rot{};
    std::uint8_t mode = 0;
    bool onGround = false;
    std::int32_t cause = 0, entityType = 0;
    if (!r.readUnsignedVarLong(rid) || !r.readVec3(pos) || !r.readVec3(rot)) return false;
    if (!r.readByte(mode) || !r.readBool(onGround) || !r.readUnsignedVarLong(riding)) return false;
    if (mode == 2) {
        // 1.26 里 teleport 字段是 varint 存在与否的差异：按 1.26 实际布局读
        if (!r.readVarInt(cause) || !r.readVarInt(entityType)) return false;
    }
    if (srcVer >= 419 && !r.readUnsignedVarLong(tick)) return false;

    w.writeUnsignedVarLong(rid);
    w.writeVec3(pos);
    w.writeVec3(rot);
    w.writeByte(mode);
    w.writeBool(onGround);
    w.writeUnsignedVarLong(riding);
    if (mode == 2) {
        w.writeVarInt(cause);
        w.writeVarInt(entityType);
    }
    if (dstVer >= 419) w.writeUnsignedVarLong(tick);
    return true;
}

bool xTakeItem(Reader& r, Writer& w, int, int) {
    std::uint64_t itemRid = 0, rid = 0;
    if (!r.readUnsignedVarLong(itemRid) || !r.readUnsignedVarLong(rid)) return false;
    w.writeUnsignedVarLong(itemRid);
    w.writeUnsignedVarLong(rid);
    return true;
}

bool xAnimate(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::int32_t  action = 0;
    std::uint64_t rid = 0;
    float         rowing = 0.0F;
    std::string   swingSource;
    bool          hasSwing = false;
    std::uint8_t  hand = 0;
    if (srcVer >= 898) {
        std::uint8_t a8 = 0;
        if (!r.readByte(a8) || !r.readUnsignedVarLong(rid) || !r.readFloat(rowing) || !r.readBool(hasSwing))
            return false;
        action = a8;
        if (hasSwing && !r.readString(swingSource)) return false;
        if (srcVer >= 924 && !r.eof() && !r.readByte(hand)) return false;
    } else {
        if (!r.readVarInt(action) || !r.readUnsignedVarLong(rid)) return false;
        if ((action == 128 || action == 129) && srcVer != 471 && !r.readFloat(rowing)) return false;
    }
    if (dstVer >= 898) {
        w.writeByte(static_cast<std::uint8_t>(action & 0xFF));
        w.writeUnsignedVarLong(rid);
        w.writeFloat(rowing);
        w.writeBool(hasSwing);
        if (hasSwing) w.writeString(swingSource);
        if (dstVer >= 924) w.writeByte(hand);
        return true;
    }
    if (action < 0 || action > 5) action = 1;
    w.writeVarInt(action);
    w.writeUnsignedVarLong(rid);
    if ((action == 128 || action == 129) && dstVer != 471) w.writeFloat(rowing);
    return true;
}

bool xBlockEvent(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::array<std::int32_t, 3> pos{};
    std::int32_t type = 0, data = 0;
    if (!readBlockPos(r, srcVer, pos) || !r.readVarInt(type) || !r.readVarInt(data)) return false;
    w.writeBlockPos(dstVer, pos);
    w.writeVarInt(type);
    w.writeVarInt(data);
    return true;
}

bool xContainerOpen(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::uint8_t id = 0, type = 0;
    std::array<std::int32_t, 3> pos{};
    std::int64_t entityRid = 0;
    if (!r.readByte(id) || !r.readByte(type) || !readBlockPos(r, srcVer, pos) || !r.readVarLong(entityRid))
        return false;
    w.writeByte(id);
    w.writeByte(type);
    w.writeBlockPos(dstVer, pos);
    w.writeVarLong(entityRid);
    return true;
}

bool xContainerSetData(Reader& r, Writer& w, int, int) {
    std::uint8_t window = 0;
    std::int32_t prop = 0, value = 0;
    if (!r.readByte(window) || !r.readVarInt(prop) || !r.readVarInt(value)) return false;
    w.writeByte(window);
    w.writeVarInt(prop);
    w.writeVarInt(value);
    return true;
}

bool xPlayerAction(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::uint64_t rid = 0;
    std::int32_t  action = 0, face = 0;
    std::array<std::int32_t, 3> pos{}, resultPos{};
    if (!r.readUnsignedVarLong(rid) || !r.readVarInt(action) || !readBlockPos(r, srcVer, pos)) return false;
    if (srcVer >= 527 && !readBlockPos(r, srcVer, resultPos)) return false;
    if (!r.readVarInt(face)) return false;
    w.writeUnsignedVarLong(rid);
    w.writeVarInt(action);
    w.writeBlockPos(dstVer, pos);
    if (dstVer >= 527) w.writeBlockPos(dstVer, resultPos);
    w.writeVarInt(face);
    return true;
}

bool xEntityMotion(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::uint64_t rid = 0;
    std::array<float, 3> vel{};
    std::uint64_t tick = 0;
    if (!r.readUnsignedVarLong(rid) || !r.readVec3(vel)) return false;
    if (srcVer >= 662 && !r.readUnsignedVarLong(tick)) return false;
    w.writeUnsignedVarLong(rid);
    w.writeVec3(vel);
    if (dstVer >= 662) w.writeUnsignedVarLong(tick);
    return true;
}

bool xEntityLink(Reader& r, Writer& w, int, int) {
    std::int64_t from = 0, to = 0;
    std::uint8_t type = 0;
    if (!r.readVarLong(from) || !r.readVarLong(to) || !r.readByte(type)) return false;
    w.writeVarLong(from);
    w.writeVarLong(to);
    w.writeByte(type);
    return true;
}

bool xModalForm(Reader& r, Writer& w, int, int) {
    std::uint64_t formId = 0;
    std::string   data;
    if (!r.readUnsignedVarLong(formId) || !r.readString(data)) return false;
    w.writeUnsignedVarLong(formId);
    w.writeString(data);
    return true;
}

bool xShowCredits(Reader& r, Writer& w, int, int) {
    std::int64_t rid = 0;
    std::int32_t status = 0;
    if (!r.readVarLong(rid) || !r.readVarInt(status)) return false;
    w.writeVarLong(rid);
    w.writeVarInt(status);
    return true;
}

bool xSetEntityData(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::uint64_t rid = 0;
    if (!r.readUnsignedVarLong(rid)) return false;
    std::vector<MetaRow> meta;
    if (!metaDecode(r, srcVer, meta)) return false;
    struct IntProp { std::int32_t idx, val; };
    struct FloatProp { std::int32_t idx; float val; };
    std::vector<IntProp> ints;
    std::vector<FloatProp> floats;
    if (srcVer >= 557) {
        std::uint32_t n = 0;
        if (!r.readUnsignedVarInt(n)) return false;
        ints.resize(n);
        for (auto& p : ints)
            if (!r.readVarInt(p.idx) || !r.readVarInt(p.val)) return false;
        if (!r.readUnsignedVarInt(n)) return false;
        floats.resize(n);
        for (auto& p : floats)
            if (!r.readVarInt(p.idx) || !r.readFloat(p.val)) return false;
    }
    std::uint64_t tick = 0;
    if (srcVer >= 685) {
        if (!r.readUnsignedVarLong(tick)) return false;
    } else {
        std::int64_t t = 0;
        if (!r.eof()) {
            if (!r.readVarLong(t)) return false;
            tick = static_cast<std::uint64_t>(t);
        }
    }
    if (dstVer >= 685) {
        w.writeUnsignedVarLong(rid);
        metaEncode(w, dstVer, meta);
        if (dstVer >= 557) {
            w.writeUnsignedVarInt(static_cast<std::uint32_t>(ints.size()));
            for (auto const& p : ints) { w.writeVarInt(p.idx); w.writeVarInt(p.val); }
            w.writeUnsignedVarInt(static_cast<std::uint32_t>(floats.size()));
            for (auto const& p : floats) { w.writeVarInt(p.idx); w.writeFloat(p.val); }
        }
        w.writeUnsignedVarLong(tick);
    } else {
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(rid));
        metaEncode(w, dstVer, meta);
        w.writeVarLong(static_cast<std::int64_t>(tick));
    }
    return true;
}

bool xUpdateBlock(Reader& r, Writer& w, int srcVer, int dstVer, TranslateCtx const& ctx) {
    std::array<std::int32_t, 3> pos{};
    std::uint32_t block = 0, flags = 0, layer = 0;
    if (!readBlockPos(r, srcVer, pos) || !r.readUnsignedVarInt(block) || !r.readUnsignedVarInt(flags) ||
        !r.readUnsignedVarInt(layer))
        return false;
    if (dstVer >= 428 && dstVer < 818) {
        std::uint32_t state = ctx.mapBlockStateFor ? ctx.mapBlockStateFor(dstVer, block) : kUnknownState;
        if (state == kUnknownState) state = fallbackStateModern(dstVer);
        block = state;
    } else if (dstVer < 428 && ctx.mapBlockState) {
        block = ctx.mapBlockState(block);
    }
    w.writeBlockPos(dstVer, pos);
    w.writeUnsignedVarInt(block);
    w.writeUnsignedVarInt(flags);
    w.writeUnsignedVarInt(layer);
    return true;
}

bool xActorMotion(Reader& r, Writer& w, int, int) {
    std::uint64_t rid = 0;
    std::array<float, 3> vel{};
    if (!r.readUnsignedVarLong(rid) || !r.readVec3(vel)) return false;
    w.writeUnsignedVarLong(rid);
    w.writeVec3(vel);
    return true;
}

bool xMobEffect(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::uint64_t rid = 0;
    std::uint8_t  event = 0;
    std::int32_t  effect = 0, amplifier = 0, duration = 0;
    bool          particles = false;
    if (!r.readUnsignedVarLong(rid) || !r.readByte(event) || !r.readVarInt(effect) || !r.readVarInt(amplifier) ||
        !r.readBool(particles) || !r.readVarInt(duration))
        return false;
    std::uint64_t tick64 = 0;
    std::uint64_t tickVar = 0;
    bool ambient = false;
    if (srcVer >= 662) {
        if (srcVer >= 975) {
            if (!r.readUnsignedVarLong(tickVar) || !r.readBool(ambient)) return false;
            tick64 = tickVar;
        } else if (srcVer >= 818) {
            // 818–974：没有 tick 字段。
        } else {
            if (!r.readU64(tick64)) return false;
            tickVar = tick64;
        }
    }
    w.writeUnsignedVarLong(rid);
    w.writeByte(event);
    w.writeVarInt(effect);
    w.writeVarInt(amplifier);
    w.writeBool(particles);
    w.writeVarInt(duration);
    if (dstVer >= 662) {
        if (dstVer >= 975) {
            w.writeUnsignedVarLong(tickVar);
            w.writeBool(ambient);
        } else if (dstVer >= 818) {
            // 818–974 无 tick。
        } else {
            w.writeU64(tick64);
        }
    }
    return true;
}

bool xBlockPick(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::array<std::int32_t, 3> pos{};
    std::uint8_t slot = 0;
    bool withData = false;
    if (!readBlockPos(r, srcVer, pos) || !r.readByte(slot) || !r.readBool(withData)) return false;
    w.writeBlockPos(dstVer, pos);
    w.writeByte(slot);
    w.writeBool(withData);
    return true;
}

bool xUpdatePlayerGameType(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::int32_t gamemode = 0, tick = 0;
    std::int64_t rid = 0;
    if (!r.readVarInt(gamemode) || !r.readVarLong(rid)) return false;
    if (srcVer >= 671 && !r.readVarInt(tick)) return false;
    w.writeVarInt(gamemode);
    w.writeVarLong(rid);
    if (dstVer >= 671) w.writeVarInt(tick);
    return true;
}

bool xChunkPublisher(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::array<std::int32_t, 3> pos{};
    std::int32_t radius = 0;
    if (!readBlockPos(r, srcVer, pos) || !r.readVarInt(radius)) return false;
    std::vector<std::pair<std::int32_t, std::int32_t>> saved;
    if (srcVer >= 544) {
        std::uint32_t n = 0;
        if (!r.readU32(n)) return false;
        saved.resize(n);
        for (auto& p : saved)
            if (!r.readVarInt(p.first) || !r.readVarInt(p.second)) return false;
    }
    w.writeBlockPos(dstVer, pos);
    w.writeVarInt(radius);
    if (dstVer >= 544) {
        w.writeU32(static_cast<std::uint32_t>(saved.size()));
        for (auto const& p : saved) { w.writeVarInt(p.first); w.writeVarInt(p.second); }
    }
    return true;
}

// ---- AddItemEntity：ItemV4 -> 旧物品结构 ----

bool xAddItemEntity(Reader& r, Writer& w, int srcVer, int dstVer, TranslateCtx const& ctx) {
    std::int64_t  eid = 0;
    std::uint64_t rid = 0;
    if (!r.readVarLong(eid) || !r.readUnsignedVarLong(rid)) return false;

    // ItemV4
    std::int16_t  networkId = 0;
    std::uint16_t count = 0;
    std::int32_t  meta = 0;
    bool          hasStack = false;
    std::int32_t  stackId = 0;
    std::uint32_t blockRuntime = 0, extraLen = 0;
    if (!r.readI16(networkId) || !r.readU16(count) || !r.readVarInt(meta) || !r.readBool(hasStack)) return false;
    if (hasStack && !r.readVarInt(stackId)) return false;
    if (!r.readUnsignedVarInt(blockRuntime) || !r.readUnsignedVarInt(extraLen)) return false;
    if (!r.skip(extraLen)) return false;

    std::uint32_t id = static_cast<std::uint32_t>(static_cast<std::uint16_t>(networkId));
    if (dstVer < 818 && ctx.mapItemId) {
        auto mapped = ctx.mapItemId(static_cast<std::uint32_t>(static_cast<std::uint16_t>(networkId)));
        if (mapped != 0) id = mapped;
    }

    std::array<float, 3> pos{}, motion{};
    if (!r.readVec3(pos) || !r.readVec3(motion)) return false;
    std::vector<MetaRow> metaRows;
    if (!metaDecode(r, srcVer, metaRows)) return false;
    bool fromFishing = false;
    if (!r.readBool(fromFishing)) return false;

    w.writeVarLong(eid);
    w.writeUnsignedVarLong(rid);
    if (dstVer >= 2168) {
        // ItemV4：i16 网络 ID、u16 数量、varint 元数据、has_stack、block_runtime、长度前缀 extra。
        w.writeI16(static_cast<std::int16_t>(static_cast<std::uint16_t>(id)));
        w.writeU16(count);
        w.writeVarInt(meta);
        w.writeBool(false);
        w.writeUnsignedVarInt(0);
        w.writeUnsignedVarInt(0);
    } else if (dstVer >= 428) {
        // 1.16.210–1.26.30 的 Item：varint 网络 ID（0 表示空），非空时带数量/元数据/extra 长度。
        w.writeVarInt(static_cast<std::int32_t>(static_cast<std::uint16_t>(id)));
        if (id != 0) {
            w.writeU16(count);
            w.writeVarInt(meta);
            w.writeBool(false);
            w.writeVarInt(0);
            w.writeUnsignedVarInt(0);
        }
    } else {
        // 1.16.100/1.16.201 旧 Item 结构：aux varint + i16 NBT 长度 + can_place/can_destroy。
        w.writeVarInt(static_cast<std::int32_t>(id));
        w.writeVarInt(((meta & 0xFFFF) << 8) | (count & 0xFF));
        w.writeI16(0); // nbt 长度
        w.writeUnsignedVarInt(0); // can_place
        w.writeUnsignedVarInt(0); // can_destroy
    }
    w.writeVec3(pos);
    w.writeVec3(motion);
    metaEncode(w, dstVer, metaRows);
    w.writeBool(fromFishing);
    return true;
}

// ---- AddPlayer ----

struct Link {
    std::int64_t from = 0, to = 0;
    std::uint8_t type = 0;
    bool         immediate = false, riderInitiated = false;
    float        angular = 0.0F;
};

struct AbilityLayer {
    std::uint16_t type = 0;
    std::uint32_t allowed = 0, enabled = 0;
    float         fly = 0.05F, verticalFly = 1.0F, walk = 0.1F;
};

struct BlockPassenger {
    bool has = false;
    std::array<std::int32_t, 3> pos{};
    std::array<float, 3> offset{};
    float rotation = 0.0F, rotationLimit = 0.0F;
    std::uint8_t emoteType = 0;
};

void writeEmptyItem(Writer& w, int dstVer) {
    if (dstVer >= 2168) {
        w.writeI16(0);
        w.writeU16(0);
        w.writeVarInt(0);
        w.writeBool(false);
        w.writeUnsignedVarInt(0);
        static constexpr std::uint8_t kEmptyExtra[10] = {};
        w.writeUnsignedVarInt(sizeof(kEmptyExtra));
        w.writeBytes(kEmptyExtra);
    } else {
        w.writeVarInt(0);
    }
}

void writeProperties(Writer& w, std::vector<std::pair<std::int32_t, std::int32_t>> const& ints,
                     std::vector<std::pair<std::int32_t, float>> const& floats) {
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(ints.size()));
    for (auto const& p : ints) { w.writeVarInt(p.first); w.writeVarInt(p.second); }
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(floats.size()));
    for (auto const& p : floats) { w.writeVarInt(p.first); w.writeFloat(p.second); }
}

bool xAddPlayer(Reader& r, Writer& w, int srcVer, int dstVer) {
    if (srcVer < 534) return false;
    std::vector<std::uint8_t>    uuid;
    std::string                  username, chatId;
    std::uint64_t                rid = 0;
    std::array<float, 3>         pos{}, motion{}, rot{};
    std::int64_t                 eid = 0;
    std::int32_t                 gamemode = 0;
    std::uint8_t                 permission = 1, commandPerm = 0;
    std::vector<MetaRow>         meta;
    std::vector<std::pair<std::int32_t, std::int32_t>> intProps;
    std::vector<std::pair<std::int32_t, float>>        floatProps;
    std::vector<AbilityLayer>    abilities;
    std::vector<Link>            links;
    BlockPassenger               passenger;
    std::string                  device;
    std::int32_t                 deviceOs = 0;

    if (!r.readBytes(16, uuid)) return false;
    if (!r.readString(username) || !r.readUnsignedVarLong(rid) || !r.readString(chatId)) return false;
    if (!r.readVec3(pos) || !r.readVec3(motion) || !r.readVec3(rot)) return false;
    // hand：来源 1.26.40+ 为 ItemV4
    if (srcVer >= 2168) {
        std::int16_t  networkId = 0;
        std::uint16_t count = 0;
        std::int32_t  m = 0, stackId = 0;
        bool          hasStack = false;
        std::uint32_t blockRuntime = 0, extraLen = 0;
        if (!r.readI16(networkId) || !r.readU16(count) || !r.readVarInt(m) || !r.readBool(hasStack)) return false;
        if (hasStack && !r.readVarInt(stackId)) return false;
        if (!r.readUnsignedVarInt(blockRuntime) || !r.readUnsignedVarInt(extraLen) || !r.skip(extraLen)) return false;
    } else {
        std::int32_t networkId = 0;
        if (!r.readVarInt(networkId)) return false;
        if (networkId != 0) {
            std::uint16_t count = 0; std::int32_t m = 0, stackId = 0; bool hasStack = false;
            std::int32_t blockRuntime = 0; std::uint32_t extraLen = 0;
            if (!r.readU16(count) || !r.readVarInt(m) || !r.readBool(hasStack)) return false;
            if (hasStack && !r.readVarInt(stackId)) return false;
            if (!r.readVarInt(blockRuntime) || !r.readUnsignedVarInt(extraLen) || !r.skip(extraLen)) return false;
        }
    }
    if (!r.readVarInt(gamemode)) return false;
    if (!metaDecode(r, srcVer, meta)) return false;
    if (srcVer >= 557) {
        std::uint32_t n = 0;
        if (!r.readUnsignedVarInt(n)) return false;
        intProps.resize(n);
        for (auto& p : intProps)
            if (!r.readVarInt(p.first) || !r.readVarInt(p.second)) return false;
        if (!r.readUnsignedVarInt(n)) return false;
        floatProps.resize(n);
        for (auto& p : floatProps)
            if (!r.readVarInt(p.first) || !r.readFloat(p.second)) return false;
    }
    if (!r.readI64(eid) || !r.readByte(permission) || !r.readByte(commandPerm)) return false;
    {
        std::uint8_t n = 0;
        if (!r.readByte(n)) return false;
        abilities.resize(n);
        for (auto& a : abilities) {
            if (!r.readU16(a.type) || !r.readU32(a.allowed) || !r.readU32(a.enabled) || !r.readFloat(a.fly))
                return false;
            if (srcVer >= 776 && !r.readFloat(a.verticalFly)) return false;
            if (!r.readFloat(a.walk)) return false;
        }
    }
    {
        std::uint32_t n = 0;
        if (!r.readUnsignedVarInt(n)) return false;
        links.resize(n);
        for (auto& l : links) {
            if (!r.readVarLong(l.from) || !r.readVarLong(l.to) || !r.readByte(l.type) || !r.readBool(l.immediate) ||
                !r.readBool(l.riderInitiated))
                return false;
            if (srcVer >= 712 && !r.readFloat(l.angular)) return false;
        }
    }
    if (srcVer >= 2225) {
        if (!r.readBool(passenger.has)) return false;
        if (passenger.has) {
            float f1 = 0.0F, f2 = 0.0F;
            if (!readBlockPos(r, srcVer, passenger.pos) || !r.readVec3(passenger.offset) || !r.readFloat(f1) ||
                !r.readFloat(f2) || !r.readByte(passenger.emoteType))
                return false;
            passenger.rotation = f1;
            passenger.rotationLimit = f2;
            // 2259（1.26.70）在骑乘姿态后补 BlockType(u64) + PackUUID(16B)。
            if (srcVer >= 2259 && !r.skip(24)) return false;
        }
    }
    if (!r.readString(device)) return false;
    if (!r.eof() && !r.readI32(deviceOs)) return false;

    if (dstVer >= 534) {
        w.writeBytes(uuid);
        w.writeString(username);
        w.writeUnsignedVarLong(rid);
        w.writeString(chatId);
        w.writeVec3(pos);
        w.writeVec3(motion);
        w.writeVec3(rot);
        writeEmptyItem(w, dstVer);
        w.writeVarInt(gamemode);
        metaEncode(w, dstVer, meta);
        if (dstVer >= 557) writeProperties(w, intProps, floatProps);
        w.writeI64(eid);
        w.writeByte(permission);
        w.writeByte(commandPerm);
        w.writeByte(static_cast<std::uint8_t>(abilities.size() > 255 ? 255 : abilities.size()));
        for (std::size_t i = 0; i < abilities.size() && i < 255; ++i) {
            auto const& a = abilities[i];
            w.writeU16(a.type);
            w.writeU32(a.allowed);
            w.writeU32(a.enabled);
            w.writeFloat(a.fly);
            if (dstVer >= 776) w.writeFloat(a.verticalFly);
            w.writeFloat(a.walk);
        }
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(links.size()));
        for (auto const& l : links) {
            w.writeVarLong(l.from);
            w.writeVarLong(l.to);
            w.writeByte(l.type);
            w.writeBool(l.immediate);
            w.writeBool(l.riderInitiated);
            if (dstVer >= 712) w.writeFloat(l.angular);
        }
        if (dstVer >= 2225) {
            w.writeBool(passenger.has);
            if (passenger.has) {
                w.writeVarInt(passenger.pos[0]);
                w.writeVarInt(passenger.pos[1]);
                w.writeVarInt(passenger.pos[2]);
                w.writeVec3(passenger.offset);
                w.writeFloat(passenger.rotation);
                w.writeFloat(passenger.rotationLimit);
                w.writeByte(passenger.emoteType);
                if (dstVer >= 2259) {
                    // 1.26.70 骑乘姿态后追加 BlockType(u64) + PackUUID(16B)
                    static constexpr std::uint8_t kZeros24[24] = {};
                    w.writeBytes(kZeros24);
                }
            }
        }
        w.writeString(device);
        w.writeI32(deviceOs);
        return true;
    }

    // 503–533：老布局，但比 1.16 多 gamemode、没有属性段。
    if (dstVer >= 503) {
        w.writeBytes(uuid);
        w.writeString(username);
        w.writeVarLong(eid);
        w.writeUnsignedVarLong(rid);
        w.writeString(chatId);
        w.writeVec3(pos);
        w.writeVec3(motion);
        w.writeVec3(rot);
        writeEmptyItem(w, dstVer);
        w.writeVarInt(gamemode);
        metaEncode(w, dstVer, meta);
        w.writeUnsignedVarInt(0); // flags1
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(commandPerm));
        w.writeUnsignedVarInt(0); // flags2
        w.writeUnsignedVarInt(1); // player_perm
        w.writeUnsignedVarInt(0); // unused
        w.writeI64(eid);          // eid2
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(links.size()));
        for (auto const& l : links) {
            w.writeVarLong(l.from);
            w.writeVarLong(l.to);
            w.writeByte(l.type);
            w.writeBool(l.immediate);
            w.writeBool(l.riderInitiated);
        }
        w.writeString(device);
        w.writeI32(deviceOs);
        return true;
    }

    // 1.16 老布局（419–431）
    w.writeBytes(uuid);
    w.writeString(username);
    w.writeVarLong(eid);
    w.writeUnsignedVarLong(rid);
    w.writeString(chatId);
    w.writeVec3(pos);
    w.writeVec3(motion);
    w.writeVec3(rot);
    w.writeVarInt(0); // 空 held item
    metaEncode(w, dstVer, meta);
    w.writeUnsignedVarInt(0);                            // flags1
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(commandPerm)); // command_perm
    w.writeUnsignedVarInt(0);                            // flags2
    w.writeUnsignedVarInt(1);                            // player_perm
    w.writeUnsignedVarInt(0);                            // unused
    w.writeI64(eid);                                     // eid2
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(links.size()));
    for (auto const& l : links) {
        w.writeVarLong(l.from);
        w.writeVarLong(l.to);
        w.writeByte(l.type);
        w.writeBool(l.immediate);
        w.writeBool(l.riderInitiated);
    }
    w.writeString(device);
    w.writeI32(deviceOs);
    return true;
}


// ---- LevelChunk：1.26 的 v9 子区块换成 1.16 能吃的 v8 调色板 ----

bool xLevelChunk(Reader& r, Writer& w, int srcVer, int dstVer, TranslateCtx const& ctx) {
    std::int32_t x = 0, z = 0, dim = 0;
    std::uint32_t subchunks = 0;
    if (!r.readVarInt(x) || !r.readVarInt(z) || !r.readVarInt(dim) || !r.readUnsignedVarInt(subchunks)) return false;

    bool          hasLimit = false;
    std::int32_t  limit = 0;
    if (srcVer >= 2168) {
        if (!r.readBool(hasLimit)) return false;
        if (hasLimit && !r.readVarInt(limit)) return false;
    }
    bool caching = false;
    if (!r.readBool(caching)) return false;
    std::vector<std::int64_t> blobs;
    if (srcVer >= 2225 || caching) {
        std::uint32_t n = 0;
        if (!r.readUnsignedVarInt(n)) return false;
        if (caching) {
            blobs.resize(n);
            for (auto& b : blobs)
                if (!r.readI64(b)) return false;
        }
    }
    std::uint32_t dataLen = 0;
    if (!r.readUnsignedVarInt(dataLen)) return false;
    std::span<const std::uint8_t> data;
    if (!r.readSpan(dataLen, data)) return false;
    bool clientBiomeUpdate = false;
    if (srcVer >= 2225 && !r.readBool(clientBiomeUpdate)) return false;

    std::vector<std::uint8_t> mapped;
    bool remapped = false;
    if (dstVer >= 419 && dstVer < 428 && ctx.mapBlockState) {
        BlockResolver        resolver;
        BlockResolver const* resolverPtr = nullptr;
        if (ctx.resolveBlock) {
            resolver = [&ctx, x, z](std::uint32_t rid, std::uint32_t section, std::uint32_t lx, std::uint32_t ly,
                                    std::uint32_t lz, std::uint32_t& stateOut) {
                return ctx.resolveBlock(rid, x, z, section, lx, ly, lz, stateOut);
            };
            resolverPtr = &resolver;
        }
        if (remapChunkV8To116(data, ctx.mapBlockState, mapped, resolverPtr) && validV8States116(mapped, isKnownState116))
            remapped = true;
        else
            mapped.clear();
    } else if (dstVer >= 428 && dstVer < 818) {
        // 1.17–1.21.90：调色板换成目标协议 state id；1.18 以前裁负层、只留 256 字节生物群系。
        BlockResolver        resolver;
        BlockResolver const* resolverPtr = nullptr;
        if (ctx.resolveBlockFor) {
            resolver = [&ctx, dstVer, x, z](std::uint32_t rid, std::uint32_t section, std::uint32_t lx,
                                            std::uint32_t ly, std::uint32_t lz, std::uint32_t& stateOut) {
                return ctx.resolveBlockFor(dstVer, rid, x, z, section, lx, ly, lz, stateOut);
            };
            resolverPtr = &resolver;
        }
        std::function<std::uint32_t(std::uint32_t)> stateFn = [&ctx, dstVer](std::uint32_t rid) {
            return ctx.mapBlockStateFor ? ctx.mapBlockStateFor(dstVer, rid) : kUnknownState;
        };
        bool pre118 = dstVer < 475;
        if (!pre118) {
            // CVES 在 475+ 以后不裁 subsection，但 1.18–1.21.90 的方块 state id 仍要按版本换。
            remapped = remapChunkV8Modern(data, stateFn, fallbackStateModern(dstVer), mapped, resolverPtr, false);
        } else {
            remapped = remapChunkV8Modern(data, stateFn, fallbackStateModern(dstVer), mapped, resolverPtr, true);
        }
        if (!remapped) mapped.clear();
    } else if (dstVer >= 818) {
        mapped.assign(data.begin(), data.end());
        remapped = true;
    }
    if (!remapped) mapped.clear();

    w.writeVarInt(x);
    w.writeVarInt(z);
    if (dstVer >= 649) w.writeVarInt(dim);
    w.writeUnsignedVarInt(dstVer >= 428 && dstVer < 475 ? 16u : subchunks);
    if (dstVer >= 2168) {
        w.writeBool(hasLimit);
        if (hasLimit) w.writeVarInt(limit);
    }
    w.writeBool(caching);
    if (dstVer >= 2168) {
        // 1.26.40 起 blobs 是固定数组（关缓存时也要写 count=0），不能沿用旧版的 switch 省略布局。
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(blobs.size()));
        for (auto b : blobs) w.writeI64(b);
    } else if (caching) {
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(blobs.size()));
        for (auto b : blobs) w.writeI64(b);
    }
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(mapped.size()));
    w.writeBytes(mapped);
    if (dstVer >= 2225) w.writeBool(clientBiomeUpdate);
    return true;
}

// ---- 资源包 ----

Bytes resourcePacksInfoFor(int ver) {
    Writer w;
    if (ver >= 766) {
        // 1.21.50 起改成 world_template + texture_packs 的新布局。
        w.writeBool(false); // must_accept
        w.writeBool(false); // has_addons
        w.writeBool(false); // has_scripts
        if (ver >= 818) w.writeBool(false); // disable_vibrant_visuals
        static constexpr std::uint8_t kZeroUuid[16] = {};
        w.writeBytes(kZeroUuid); // world_template.uuid
        w.writeString(""); // world_template.version
        w.writeI16(0); // texture_packs
        return w.take();
    }
    w.writeBool(false); // must accept
    if (ver >= 662) w.writeBool(false); // has addons
    w.writeBool(false); // scripting enabled
    if (ver >= 448) w.writeBool(false); // forcing server packs enabled
    w.writeI16(0);
    w.writeI16(0);
    if (ver >= 618) w.writeUnsignedVarInt(0); // CDN entries
    return w.take();
}

Bytes resourcePackStackFor(int ver, std::string const& version) {
    Writer w;
    w.writeBool(false);
    if (ver >= 898) {
        w.writeUnsignedVarInt(0);
    } else {
        w.writeUnsignedVarInt(0);
        w.writeUnsignedVarInt(0);
    }
    w.writeString(version);
    w.writeI32(0);
    w.writeBool(false);
    if (ver >= 2259) w.writeByte(0); // editor_pack_types
    else if (ver >= 671) w.writeBool(false); // has editor packs
    return w.take();
}

Bytes resourcePacksInfo422() { return resourcePacksInfoFor(422); }
Bytes resourcePackStack419(std::string const& version) { return resourcePackStackFor(419, version); }

bool xAvailableCommands(Reader& r, Writer& w, int srcVer, int dstVer) {
    auto rdU32 = [&](std::uint32_t& v) { std::int32_t t = 0; if (!r.readI32(t)) return false; v = static_cast<std::uint32_t>(t); return true; };
    std::uint32_t valuesLen = 0;
    if (!r.readUnsignedVarInt(valuesLen)) return false;
    std::vector<std::string> enumValues;
    enumValues.reserve(valuesLen);
    for (std::uint32_t i = 0; i < valuesLen; ++i) { std::string s; if (!r.readString(s)) return false; enumValues.push_back(std::move(s)); }
    std::vector<std::string> chainedValues;
    if (srcVer >= 594) {
        std::uint32_t n = 0; if (!r.readUnsignedVarInt(n)) return false;
        for (std::uint32_t i = 0; i < n; ++i) { std::string s; if (!r.readString(s)) return false; chainedValues.push_back(std::move(s)); }
    }
    std::vector<std::string> suffixes;
    { std::uint32_t n = 0; if (!r.readUnsignedVarInt(n)) return false;
      for (std::uint32_t i = 0; i < n; ++i) { std::string s; if (!r.readString(s)) return false; suffixes.push_back(std::move(s)); } }
    struct EnumDef { std::string name; std::vector<std::uint32_t> values; };
    std::vector<EnumDef> enums;
    { std::uint32_t n = 0; if (!r.readUnsignedVarInt(n)) return false;
      for (std::uint32_t i = 0; i < n; ++i) {
        EnumDef e; if (!r.readString(e.name)) return false;
        std::uint32_t m = 0; if (!r.readUnsignedVarInt(m)) return false;
        for (std::uint32_t j = 0; j < m; ++j) { std::uint32_t v = 0; if (srcVer >= 898 ? !rdU32(v) : !r.readUnsignedVarInt(v)) return false; e.values.push_back(v); }
        enums.push_back(std::move(e));
      } }
    struct ChainDef { std::string name; std::vector<std::pair<std::uint32_t, std::uint32_t>> pairs; };
    std::vector<ChainDef> chains;
    if (srcVer >= 594) {
        std::uint32_t n = 0; if (!r.readUnsignedVarInt(n)) return false;
        for (std::uint32_t i = 0; i < n; ++i) {
            ChainDef c; if (!r.readString(c.name)) return false;
            std::uint32_t m = 0; if (!r.readUnsignedVarInt(m)) return false;
            for (std::uint32_t j = 0; j < m; ++j) {
                std::uint32_t a = 0, b = 0;
                if (srcVer >= 898) { if (!r.readUnsignedVarInt(a) || !r.readUnsignedVarInt(b)) return false; }
                else { std::uint16_t aa=0, bb=0; if (!r.readU16(aa) || !r.readU16(bb)) return false; a=aa; b=bb; }
                c.pairs.emplace_back(a, b);
            }
            chains.push_back(std::move(c));
        }
    }
    struct Param { std::string name; std::uint16_t valueType = 1, enumType = 16; bool optional = false; std::uint8_t options = 0; };
    struct Overload { bool chaining = false; std::vector<Param> params; };
    struct Cmd { std::string name, desc, perm; std::uint16_t flags = 0; std::int32_t alias = 0; std::vector<std::uint32_t> offsets; std::vector<Overload> overloads; };
    std::vector<Cmd> cmds;
    { std::uint32_t n = 0; if (!r.readUnsignedVarInt(n)) return false;
      for (std::uint32_t i = 0; i < n; ++i) {
        Cmd c; if (!r.readString(c.name) || !r.readString(c.desc)) return false;
        if (srcVer >= 448) { if (!r.readU16(c.flags)) return false; } else { std::uint8_t b = 0; if (!r.readByte(b)) return false; c.flags = b; }
        if (srcVer >= 898) { if (!r.readString(c.perm)) return false; } else { std::uint8_t b = 0; if (!r.readByte(b)) return false; static char const* pm[] = {"normal","operator","automation","host","owner","internal"}; c.perm = b < 6 ? pm[b] : "normal"; }
        if (!r.readI32(c.alias)) return false;
        if (srcVer >= 594) {
            std::uint32_t m = 0; if (!r.readUnsignedVarInt(m)) return false;
            for (std::uint32_t j = 0; j < m; ++j) { std::uint32_t v = 0; if (srcVer >= 898 ? !rdU32(v) : !r.readUnsignedVarInt(v)) return false; c.offsets.push_back(v); }
        }
        std::uint32_t oc = 0; if (!r.readUnsignedVarInt(oc)) return false;
        for (std::uint32_t j = 0; j < oc; ++j) {
            Overload ov;
            if (srcVer >= 594 && !r.readBool(ov.chaining)) return false;
            std::uint32_t pc = 0; if (!r.readUnsignedVarInt(pc)) return false;
            for (std::uint32_t k = 0; k < pc; ++k) {
                Param p; if (!r.readString(p.name) || !r.readU16(p.valueType) || !r.readU16(p.enumType) || !r.readBool(p.optional) || !r.readByte(p.options)) return false;
                ov.params.push_back(std::move(p));
            }
            c.overloads.push_back(std::move(ov));
        }
        cmds.push_back(std::move(c));
      } }
    struct Dyn { std::string name; std::vector<std::string> values; };
    std::vector<Dyn> dyns;
    { std::uint32_t n = 0; if (!r.readUnsignedVarInt(n)) return false;
      for (std::uint32_t i = 0; i < n; ++i) {
        Dyn d; if (!r.readString(d.name)) return false;
        std::uint32_t m = 0; if (!r.readUnsignedVarInt(m)) return false;
        for (std::uint32_t j = 0; j < m; ++j) { std::string s; if (!r.readString(s)) return false; d.values.push_back(std::move(s)); }
        dyns.push_back(std::move(d));
      } }
    struct Con { std::int32_t vi = 0, ei = 0; std::vector<std::uint8_t> cs; };
    std::vector<Con> cons;
    { std::uint32_t n = 0; if (!r.readUnsignedVarInt(n)) return false;
      for (std::uint32_t i = 0; i < n; ++i) {
        Con c; if (!r.readI32(c.vi) || !r.readI32(c.ei)) return false;
        std::uint32_t m = 0; if (!r.readUnsignedVarInt(m)) return false;
        for (std::uint32_t j = 0; j < m; ++j) { std::uint8_t b = 0; if (!r.readByte(b)) return false; c.cs.push_back(b); }
        cons.push_back(std::move(c));
      } }

    w.writeUnsignedVarInt(valuesLen);
    for (auto const& s : enumValues) w.writeString(s);
    if (dstVer >= 594) { w.writeUnsignedVarInt(static_cast<std::uint32_t>(chainedValues.size())); for (auto const& s : chainedValues) w.writeString(s); }
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(suffixes.size()));
    for (auto const& s : suffixes) w.writeString(s);
    auto enumFmt = [&](std::uint32_t v) -> int { return v <= 0x100 ? 0 : (v <= 0x10000 ? 1 : 2); };
    int fmt = enumFmt(valuesLen);
    auto wrEnumVal = [&](std::uint32_t v) { if (dstVer >= 898) w.writeI32(static_cast<std::int32_t>(v)); else if (fmt == 0) w.writeByte(static_cast<std::uint8_t>(v)); else if (fmt == 1) w.writeU16(static_cast<std::uint16_t>(v)); else w.writeI32(static_cast<std::int32_t>(v)); };
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(enums.size()));
    for (auto const& e : enums) { w.writeString(e.name); w.writeUnsignedVarInt(static_cast<std::uint32_t>(e.values.size())); for (auto v : e.values) wrEnumVal(v); }
    if (dstVer >= 594) {
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(chains.size()));
        for (auto const& c : chains) {
            w.writeString(c.name); w.writeUnsignedVarInt(static_cast<std::uint32_t>(c.pairs.size()));
            for (auto [a, b] : c.pairs) {
                if (dstVer >= 898) { w.writeUnsignedVarInt(a); w.writeUnsignedVarInt(b); }
                else { w.writeU16(static_cast<std::uint16_t>(a)); w.writeU16(static_cast<std::uint16_t>(b)); }
            }
        }
    }
    // 源 1.26 value_type 编号 -> 语义，再按目标协议段落到对应值表（与 CVES commands/available.py 一致）。
    enum Sem {
        SInt, SFloat, SValue, SWildcardInt, SOperator, SCommandOperator, STarget, SWildcardTarget,
        SFilePath, SIntegerRange, SEquipmentSlots, SString, SBlockPosition, SPosition, SMessage,
        SRawText, SJson, SBlockStates, SCommand, SUnknown
    };
    auto semanticOf = [](std::uint16_t t) -> Sem {
        switch (t) {
            case 1: return SInt; case 3: return SFloat; case 4: return SValue; case 5: return SWildcardInt;
            case 6: return SOperator; case 7: return SCommandOperator; case 8: return STarget;
            case 10: return SWildcardTarget; case 17: return SFilePath; case 23: return SIntegerRange;
            case 43: return SEquipmentSlots; case 44: return SString; case 52: return SBlockPosition;
            case 53: return SPosition; case 55: return SMessage; case 58: return SRawText;
            case 62: return SJson; case 71: return SBlockStates; case 75: return SCommand;
            default: return SUnknown;
        }
    };
    auto mapType = [&](std::uint16_t t) -> std::uint16_t {
        Sem sem = semanticOf(t);
        int group = dstVer < 428 ? 422 : dstVer < 503 ? 428 : dstVer < 527 ? 503
                  : dstVer < 582 ? 527 : dstVer < 975 ? 582 : 975;
        auto lookup = [&](Sem x) -> std::uint16_t {
            switch (x) {
                case SInt: return 1;
                case SFloat: return group < 527 ? 2 : 3;
                case SValue: return group < 527 ? 3 : 4;
                case SWildcardInt: return group < 527 ? 4 : 5;
                case SOperator: return group < 527 ? 5 : 6;
                case SCommandOperator: return group < 527 ? 0 : 7;
                case STarget: return group == 422 ? 6 : group == 428 ? 6 : group == 503 ? 7 : group == 527 ? 8 : 8;
                case SWildcardTarget: return group == 503 ? 9 : group == 527 ? 10 : group >= 582 ? 10 : 0;
                case SFilePath: return group == 422 ? 14 : group == 428 ? 16 : group == 503 ? 16 : group == 527 ? 17 : 17;
                case SIntegerRange: return group >= 527 ? 23 : 0;
                case SEquipmentSlots: return group == 527 ? 38 : group == 582 ? 43 : group >= 975 ? 43 : 0;
                case SString: return group == 422 ? 29 : group == 428 ? 32 : group == 503 ? 38 : group == 527 ? 39 : group == 582 ? 44 : 44;
                case SBlockPosition: return group == 503 ? 46 : group == 527 ? 47 : group >= 582 ? 52 : 0;
                case SPosition: return group == 422 ? 37 : group == 428 ? 40 : group == 503 ? 47 : group == 527 ? 48 : group == 582 ? 53 : 53;
                case SMessage: return group == 422 ? 41 : group == 428 ? 44 : group == 503 ? 50 : group == 527 ? 51 : group == 582 ? 55 : 55;
                case SRawText: return group == 422 ? 43 : group == 428 ? 46 : group == 503 ? 52 : group == 527 ? 53 : group == 582 ? 58 : 58;
                case SJson: return group == 422 ? 46 : group == 428 ? 50 : group == 503 ? 56 : group == 527 ? 57 : group == 582 ? 62 : 62;
                case SBlockStates: return group == 527 ? 67 : group >= 582 ? 71 : 0;
                case SCommand: return group == 422 ? 53 : group == 428 ? 63 : group == 503 ? 69 : group == 527 ? 70 : group == 582 ? 74 : 75;
                default: return 0;
            }
        };
        std::uint16_t v = lookup(sem);
        // CVES 的降级顺序：command_operator->operator、wildcard_target->target、
        // integer_range->int、equipment_slots/block_states->string；其余查不到直接 string。
        for (int guard = 0; v == 0 && guard < 3; ++guard) {
            if (sem == SCommandOperator) sem = SOperator;
            else if (sem == SWildcardTarget || sem == SWildcardInt) sem = STarget;
            else if (sem == SIntegerRange) sem = SInt;
            else if (sem == SEquipmentSlots || sem == SBlockStates) sem = SString;
            else break;
            v = lookup(sem);
        }
        if (v == 0) v = lookup(SString);
        return v;
    };
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(cmds.size()));
    for (auto const& c : cmds) {
        w.writeString(c.name); w.writeString(c.desc);
        if (dstVer >= 448) w.writeU16(c.flags); else w.writeByte(static_cast<std::uint8_t>(c.flags & 0xFF));
        if (dstVer >= 898) w.writeString(c.perm);
        else {
            std::uint8_t p = 0;
            if (c.perm == "operator") p = 1; else if (c.perm == "automation") p = 2; else if (c.perm == "host") p = 3; else if (c.perm == "owner") p = 4; else if (c.perm == "internal") p = 5;
            w.writeByte(p);
        }
        w.writeI32(c.alias);
        if (dstVer >= 594) {
            w.writeUnsignedVarInt(static_cast<std::uint32_t>(c.offsets.size()));
            for (auto o : c.offsets) { if (dstVer >= 898) w.writeI32(static_cast<std::int32_t>(o)); else w.writeU16(static_cast<std::uint16_t>(o)); }
        }
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(c.overloads.size()));
        for (auto const& ov : c.overloads) {
            if (dstVer >= 594) w.writeBool(ov.chaining);
            w.writeUnsignedVarInt(static_cast<std::uint32_t>(ov.params.size()));
            for (auto const& p : ov.params) {
                w.writeString(p.name); w.writeU16(mapType(p.valueType)); w.writeU16(p.enumType); w.writeBool(p.optional); w.writeByte(p.options);
            }
        }
    }
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(dyns.size()));
    for (auto const& d : dyns) { w.writeString(d.name); w.writeUnsignedVarInt(static_cast<std::uint32_t>(d.values.size())); for (auto const& s : d.values) w.writeString(s); }
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(cons.size()));
    for (auto const& c : cons) { w.writeI32(c.vi); w.writeI32(c.ei); w.writeUnsignedVarInt(static_cast<std::uint32_t>(c.cs.size())); for (auto b : c.cs) w.writeByte(b); }
    return true;
}


bool xCommandOutput(Reader& r, Writer& w, int srcVer, int dstVer) {
    // 1.26（898+/2259）CommandOutput：现代 CommandOrigin（string origin_name + uuid + request_id + i64 player_id）
    // + string out_type + u32 success + 消息数组 + 可选 data；1.16.201 是 uvarint origin + uuid + request_id + u8 type + uvarint 计数。
    std::string originName, requestId;
    std::span<const std::uint8_t> uuid;
    std::int64_t playerId = 0;
    if (!r.readString(originName) || !r.readSpan(16, uuid) || !r.readString(requestId) || !r.readI64(playerId)) return false;
    if (originName.empty()) originName = "player";
    std::string kind;
    if (!r.readString(kind)) return false;
    static char const* kinds[] = {"none", "lastoutput", "silent", "alloutput", "dataset"};
    std::uint8_t outType = 0;
    for (std::uint8_t i = 0; i < 5; ++i) if (kind == kinds[i]) { outType = i; break; }
    std::int32_t successRaw = 0;
    if (!r.readI32(successRaw)) return false;
    std::uint32_t success = static_cast<std::uint32_t>(successRaw);
    std::uint32_t msgCount = 0;
    if (!r.readUnsignedVarInt(msgCount)) return false;
    struct Msg { bool internal = false; std::string id; std::vector<std::string> params; bool hasRaw = false; std::string raw; };
    std::vector<Msg> msgs;
    msgs.reserve(msgCount);
    for (std::uint32_t i = 0; i < msgCount; ++i) {
        Msg m;
        if (!r.readString(m.id) || !r.readBool(m.internal)) return false;
        std::uint32_t pc = 0;
        if (!r.readUnsignedVarInt(pc)) return false;
        for (std::uint32_t j = 0; j < pc; ++j) {
            std::string s; if (!r.readString(s)) return false; m.params.push_back(std::move(s));
        }
        if (srcVer >= 2259) {
            if (!r.readBool(m.hasRaw)) return false;
            if (m.hasRaw && !r.readString(m.raw)) return false;
        }
        msgs.push_back(std::move(m));
    }
    bool hasData = false;
    std::string data;
    if (!r.readBool(hasData)) return false;
    if (hasData && !r.readString(data)) return false;

    if (dstVer >= 898) {
        // 现代 CommandOutput：origin_name 字符串 + uuid + request_id + i64 player_id，
        // 输出类型名、u32 成功计数、消息（1.26.70+ 带可选 raw_message）、可选 data。
        if (originName.empty()) originName = "player";
        static char const* names[] = {"none", "lastoutput", "silent", "alloutput", "dataset"};
        w.writeString(originName);
        w.writeBytes(uuid);
        w.writeString(requestId);
        w.writeI64(playerId);
        w.writeString(names[outType]);
        w.writeU32(success);
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(msgs.size()));
        for (auto const& m : msgs) {
            w.writeString(m.id);
            w.writeBool(m.internal);
            w.writeUnsignedVarInt(static_cast<std::uint32_t>(m.params.size()));
            for (auto const& p : m.params) w.writeString(p);
            if (dstVer >= 2259) {
                w.writeBool(m.hasRaw);
                if (m.hasRaw) w.writeString(m.raw);
            }
        }
        w.writeBool(hasData);
        if (hasData) w.writeString(data);
        return true;
    }

    // origin_name -> 1.16 CommandOrigin 枚举；玩家来源默认 0。
    std::uint32_t origin = 0;
    if (originName == "commandblock") origin = 1;
    else if (originName == "minecraftcommand") origin = 2;
    else if (originName == "entity") origin = 3;
    else if (originName == "virtual") origin = 4;
    w.writeUnsignedVarInt(origin);
    w.writeBytes(uuid);
    w.writeString(requestId);
    if (origin == 3 || origin == 4) w.writeVarLong(playerId);
    w.writeByte(outType);
    w.writeUnsignedVarInt(success);
    w.writeUnsignedVarInt(static_cast<std::uint32_t>(msgs.size()));
    for (auto const& m : msgs) {
        w.writeBool(m.internal);
        w.writeString(m.id);
        w.writeUnsignedVarInt(static_cast<std::uint32_t>(m.params.size()));
        for (auto const& p : m.params) w.writeString(p);
    }
    if (outType == 4) w.writeString(data);
    return true;
}

bool xNetworkSettings(Reader& r, Writer& w, int srcVer, int dstVer) {
    std::uint16_t threshold = 0, algorithm = 0;
    bool          throttleEnabled = false;
    std::uint8_t  throttleThreshold = 0, sctp = 0;
    float         throttleScalar = 0.0F;
    if (!r.readU16(threshold)) return false;
    if (srcVer >= 554) {
        if (!r.readU16(algorithm) || !r.readBool(throttleEnabled) || !r.readByte(throttleThreshold) ||
            !r.readFloat(throttleScalar))
            return false;
    }
    if (srcVer >= 2259 && !r.readByte(sctp)) return false;

    w.writeU16(threshold);
    if (dstVer >= 554) {
        w.writeU16(algorithm);
        w.writeBool(throttleEnabled);
        w.writeByte(throttleThreshold);
        w.writeFloat(throttleScalar);
    }
    if (dstVer >= 2259) w.writeByte(sctp);
    return true;
}

struct Entry {
    char const*     name;
    int             id;
    bool (*fn)(Reader&, Writer&, int, int);
};

Entry const* findEntry(std::string_view name) {
    static Entry const kTable[] = {
        {"PlayStatusPacket", 2, xPlayStatus},
        {"DisconnectPacket", 5, xDisconnect},
        {"NetworkSettingsPacket", 143, xNetworkSettings},
        {"CommandOutputPacket", 79, xCommandOutput},
        {"AvailableCommandsPacket", 76, xAvailableCommands},
        {"TextPacket", 9, xText},
        {"SetTimePacket", 10, xVarInt1},
        {"SetDifficultyPacket", 60, xUVarInt1},
        {"ChunkRadiusUpdatedPacket", 70, xVarInt1},
        {"SetPlayerGameTypePacket", 62, xVarInt1},
        {"LevelEventPacket", 25, xLevelEvent},
        {"PlaySoundPacket", 86, xPlaySound},
        {"RespawnPacket", 45, xRespawn},
        {"ContainerClosePacket", 47, xContainerClose},
        {"SetSpawnPositionPacket", 43, xSetSpawnPosition},
        {"MovePlayerPacket", 19, xMovePlayer},
        {"TakeItemEntityPacket", 17, xTakeItem},
        {"AnimatePacket", 44, xAnimate},
        {"SetHealthPacket", 42, xVarInt1},
        {"BlockEventPacket", 26, xBlockEvent},
        {"ContainerOpenPacket", 46, xContainerOpen},
        {"ContainerSetDataPacket", 51, xContainerSetData},
        {"PlayerActionPacket", 36, xPlayerAction},
        {"SetEntityMotionPacket", 28, xEntityMotion},
        {"SetCommandsEnabledPacket", 59, xBool1},
        {"SetDefaultGameTypePacket", 105, xVarInt1},
        {"SetEntityLinkPacket", 41, xEntityLink},
        {"ModalFormRequestPacket", 100, xModalForm},
        {"ShowCreditsPacket", 75, xShowCredits},
        {"SetEntityDataPacket", 39, xSetEntityData},
        {"UpdateBlockPacket", 21, nullptr},
        {"RemoveActorPacket", 14, nullptr},
        {"SetActorMotionPacket", 40, xActorMotion},
        {"MobEffectPacket", 124, xMobEffect},
        {"BlockPickRequestPacket", 34, xBlockPick},
        {"UpdatePlayerGameTypePacket", 151, xUpdatePlayerGameType},
        {"NetworkChunkPublisherUpdatePacket", 121, xChunkPublisher},
        {"SetLastHurtByPacket", 96, xVarInt1},
        {"AddItemEntityPacket", 15, nullptr},
        {"AddPlayerPacket", 12, nullptr},
    };
    for (auto const& e : kTable)
        if (name == e.name) return &e;
    return nullptr;
}

bool xRemoveActor(Reader& r, Writer& w, int, int) {
    std::int64_t rid = 0;
    if (!r.readVarLong(rid)) return false;
    w.writeVarLong(rid);
    return true;
}

} // namespace

int serverPacketId(std::string_view name) {
    if (name == "StartGamePacket") return 11;
    if (name == "ResourcePacksInfoPacket") return 6;
    if (name == "ResourcePackStackPacket") return 7;
    if (name == "LevelChunkPacket") return 58;
    auto const* e = findEntry(name);
    return e ? e->id : -1;
}

const char* packetNameById(int id) {
    switch (id) {
        case 11: return "StartGamePacket";
        case 6: return "ResourcePacksInfoPacket";
        case 7: return "ResourcePackStackPacket";
        case 58: return "LevelChunkPacket";
        default: break;
    }
    static Entry const kTable[] = {
        {"PlayStatusPacket", 2, nullptr},          {"DisconnectPacket", 5, nullptr},
        {"NetworkSettingsPacket", 143, nullptr},
        {"AvailableCommandsPacket", 76, nullptr},
        {"TextPacket", 9, nullptr},                {"SetTimePacket", 10, nullptr},
        {"SetDifficultyPacket", 60, nullptr},      {"ChunkRadiusUpdatedPacket", 70, nullptr},
        {"SetPlayerGameTypePacket", 62, nullptr},  {"LevelEventPacket", 25, nullptr},
        {"PlaySoundPacket", 86, nullptr},          {"RespawnPacket", 45, nullptr},
        {"ContainerClosePacket", 47, nullptr},     {"SetSpawnPositionPacket", 43, nullptr},
        {"MovePlayerPacket", 19, nullptr},         {"TakeItemEntityPacket", 17, nullptr},
        {"AnimatePacket", 44, nullptr},            {"SetHealthPacket", 42, nullptr},
        {"BlockEventPacket", 26, nullptr},         {"ContainerOpenPacket", 46, nullptr},
        {"ContainerSetDataPacket", 51, nullptr},   {"PlayerActionPacket", 36, nullptr},
        {"SetEntityMotionPacket", 28, nullptr},    {"SetCommandsEnabledPacket", 59, nullptr},
        {"SetDefaultGameTypePacket", 105, nullptr},{"SetEntityLinkPacket", 41, nullptr},
        {"ModalFormRequestPacket", 100, nullptr},  {"ShowCreditsPacket", 75, nullptr},
        {"CommandOutputPacket", 79, nullptr},
        {"SetEntityDataPacket", 39, nullptr},      {"UpdateBlockPacket", 21, nullptr},
        {"RemoveActorPacket", 14, nullptr},        {"SetActorMotionPacket", 40, nullptr},
        {"MobEffectPacket", 124, nullptr},         {"BlockPickRequestPacket", 34, nullptr},
        {"UpdatePlayerGameTypePacket", 151, nullptr},{"NetworkChunkPublisherUpdatePacket", 121, nullptr},
        {"SetLastHurtByPacket", 96, nullptr},      {"AddItemEntityPacket", 15, nullptr},
        {"AddPlayerPacket", 12, nullptr},
    };
    for (auto const& e : kTable)
        if (e.id == id) return e.name;
    return nullptr;
}

std::optional<Bytes> translatePacket(std::string_view              name,
                                     std::span<const std::uint8_t> payload,
                                     int                           srcVer,
                                     int                           dstVer,
                                     TranslateCtx const&           ctx) {
    if (name == "StartGamePacket") {
        StartGameHeader h;
        if (!parseStartGameHeader(payload, h)) return std::nullopt;
        StartGameInfo info = ctx.startGame;
        auto const known = clientVersionForProtocol(dstVer);
        if (!known.empty()) info.version = known;
        info.yOffset64 = dstVer < 475; // 1.18 以前世界高度 0..255，spawn/pos 都 +64
        if (dstVer >= 428) return buildStartGameModern(h, info, dstVer);
        return buildStartGame419(h, info);
    }
    if (name == "ResourcePacksInfoPacket") return resourcePacksInfoFor(dstVer);
    if (name == "ResourcePackStackPacket") {
        std::string version = ctx.startGame.version;
        auto const known = clientVersionForProtocol(dstVer);
        if (!known.empty()) version = known;
        if (version.empty()) version = "1.16.201";
        return resourcePackStackFor(dstVer, version);
    }

    Reader r(payload);
    Writer w;
    if (name == "UpdateBlockPacket") {
        if (!xUpdateBlock(r, w, srcVer, dstVer, ctx)) return std::nullopt;
        return w.take();
    }
    if (name == "AddItemEntityPacket") {
        if (!xAddItemEntity(r, w, srcVer, dstVer, ctx)) return std::nullopt;
        return w.take();
    }
    if (name == "AddPlayerPacket") {
        if (!xAddPlayer(r, w, srcVer, dstVer)) return std::nullopt;
        return w.take();
    }
    if (name == "LevelChunkPacket") {
        if (!xLevelChunk(r, w, srcVer, dstVer, ctx)) return std::nullopt;
        return w.take();
    }
    if (name == "RemoveActorPacket") {
        if (!xRemoveActor(r, w, srcVer, dstVer)) return std::nullopt;
        return w.take();
    }
    auto const* e = findEntry(name);
    if (!e || !e->fn) return std::nullopt;
    if (!e->fn(r, w, srcVer, dstVer)) return std::nullopt;
    return w.take();
}

} // namespace cvll::core