// 协议原语的单元测试：Linux g++ 直接编译，不需要 LeviLamina。
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "core/Protocol.h"
#include "core/StartGame.h"

using namespace crossversion::core;

namespace {

int gFailed = 0;
int gPassed = 0;

void check(bool cond, char const* what) {
    if (cond) {
        ++gPassed;
    } else {
        ++gFailed;
        std::printf("FAIL: %s\n", what);
    }
}

void testVarIntRoundTrip() {
    for (std::uint32_t v : {0u, 1u, 127u, 128u, 300u, 16383u, 16384u, 0x7FFFFFFFu, 0xFFFFFFFFu}) {
        Writer w;
        w.writeUnsignedVarInt(v);
        Reader r(w.bytes());
        std::uint32_t got = 0;
        check(r.readUnsignedVarInt(got) && got == v, "unsigned varint round trip");
        check(r.eof(), "unsigned varint consumes all bytes");
    }
}

void testZigZag() {
    for (std::int32_t v : {0, -1, 1, -2, 2, 127, -128, 1234567, -1234567,
                           std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()}) {
        check(zigzagDecode32(zigzagEncode32(v)) == v, "zigzag32 round trip");
        Writer w;
        w.writeVarInt(v);
        Reader r(w.bytes());
        std::int32_t got = 0;
        check(r.readVarInt(got) && got == v, "varint round trip");
    }
    std::int64_t const longCases[] = {
        std::int64_t{0}, std::int64_t{-1}, std::int64_t{1},
        std::int64_t{-1234567890123}, std::int64_t{1234567890123},
        std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::max(),
    };
    for (std::int64_t v : longCases) {
        check(zigzagDecode64(zigzagEncode64(v)) == v, "zigzag64 round trip");
        Writer w;
        w.writeVarLong(v);
        Reader r(w.bytes());
        std::int64_t got = 0;
        check(r.readVarLong(got) && got == v, "varlong round trip");
    }
}

void testStrings() {
    Writer w;
    w.writeString("minecraft:grass_block");
    w.writeString("");
    w.writeByte(0xAA);
    Reader r(w.bytes());
    std::string a, b;
    check(r.readString(a) && a == "minecraft:grass_block", "string round trip");
    check(r.readString(b) && b.empty(), "empty string round trip");
    std::uint8_t tail = 0;
    check(r.readByte(tail) && tail == 0xAA, "byte after strings");
    check(r.eof(), "string reader at end");
}

void testTruncated() {
    std::vector<std::uint8_t> bad{0x80, 0x80}; // varint 缺尾字节
    Reader r1(bad);
    std::uint32_t v = 0;
    check(!r1.readUnsignedVarInt(v), "truncated varint fails");

    std::vector<std::uint8_t> badStr{0x10, 'a', 'b'}; // 声称 16 字节，只有 2 字节
    Reader r2(badStr);
    std::string s;
    check(!r2.readString(s), "truncated string fails");
}

void testStartGame419() {
    // 模拟 1.26 服务端 StartGame 头部（新玩家先给 fallback gamemode=5）
    Writer srv;
    srv.writeVarLong(1001);
    srv.writeUnsignedVarLong(2002);
    srv.writeVarInt(5);
    srv.writeVec3({-24.5F, 72.0F, -67.5F});
    srv.writeVec2({90.0F, 0.0F});

    StartGameHeader h;
    check(parseStartGameHeader(srv.bytes(), h), "StartGame header parsed");
    check(h.eid == 1001 && h.rid == 2002 && h.gamemode == 5, "StartGame header fields");
    check(h.pos[1] == 72.0F && h.rot[0] == 90.0F, "StartGame header pos/rot");

    StartGameInfo info;
    info.spawn = {-24, 70, -68};
    info.tick  = 3717270;
    auto out = buildStartGame419(h, info);

    Reader r(out);
    bool ok = true;
    std::int64_t eid = 0;
    std::uint64_t rid = 0;
    std::int32_t gm = -1;
    std::array<float, 3> pos{};
    std::array<float, 2> rot{};
    ok &= r.readVarLong(eid) && eid == 1001;
    ok &= r.readUnsignedVarLong(rid) && rid == 2002;
    ok &= r.readVarInt(gm) && gm == 0; // fallback 5 落成 survival
    ok &= r.readVec3(pos);
    ok &= r.readVec2(rot);
    check(ok, "419 header readable");
    check(gm == 0, "419 gamemode fallback -> survival");
    check(pos[0] == -23.5F && pos[1] == 135.2F && pos[2] == -67.5F, "419 pos = spawn+0.5/+1.2/+0.5");
    check(rot[0] == 90.0F && rot[1] == 0.0F, "419 rot");

    std::int32_t v32 = 0, dim = -1, gen = -1, lgm = -1, diff = -1;
    std::int16_t v16 = 0;
    std::uint32_t uv = 0;
    std::string str;
    bool b = false;
    float f = 0.0F;
    std::array<std::int32_t, 3> sp{};

    ok = true;
    ok &= r.readVarInt(v32);        // seed
    ok &= r.readI16(v16);           // spawn biome type
    ok &= r.readString(str);        // custom biome name
    ok &= r.readVarInt(dim);
    ok &= r.readVarInt(gen);
    ok &= r.readVarInt(lgm);
    ok &= r.readVarInt(diff);
    ok &= r.readBlockPos(419, sp);
    check(ok, "419 level settings prefix readable");
    check(dim == 0 && gen == 1 && lgm == 0 && diff == 1, "419 level settings values");
    check(sp[0] == -24 && sp[1] == 134 && sp[2] == -68, "419 spawn blockpos y+64");

    ok = true;
    ok &= r.readBool(b);            // achievements disabled
    ok &= r.readVarInt(v32);        // day cycle
    ok &= r.readVarInt(v32);        // edu offers
    ok &= r.readBool(b);            // edu features
    ok &= r.readString(str);        // edu production id
    ok &= r.readFloat(f) && r.readFloat(f);
    ok &= r.readBool(b) && r.readBool(b) && r.readBool(b); // platform locked/multiplayer/lan
    ok &= r.readVarInt(v32) && r.readVarInt(v32);          // xbl / platform broadcast
    ok &= r.readBool(b) && r.readBool(b);                  // commands / texture packs required
    ok &= r.readUnsignedVarInt(uv);                        // gamerules
    ok &= r.readI32(v32);                                  // experiments
    ok &= r.readBool(b) && r.readBool(b) && r.readBool(b); // toggled / bonus chest / map
    ok &= r.readVarInt(v32);                               // player permission
    ok &= r.readI32(v32);                                  // chunk tick range
    ok &= r.readBool(b) && r.readBool(b) && r.readBool(b) && r.readBool(b); // 4 locks
    ok &= r.readBool(b) && r.readBool(b) && r.readBool(b); // template / villagers
    check(ok, "419 level settings rest readable");
    ok &= r.readString(str) && str == "1.16.201";          // vanilla version
    ok &= r.readI32(v32) && r.readI32(v32);                // limited w/h
    ok &= r.readBool(b) && r.readBool(b);                  // nether / experimental
    ok &= r.readString(str) && str == "Bedrock level";     // level id
    ok &= r.readString(str) && str == "Endstone Server";   // level name
    ok &= r.readString(str);                               // premium template
    ok &= r.readBool(b);                                   // trial
    ok &= r.readVarInt(v32);                               // authoritative movement mode
    std::int64_t tick = 0;
    ok &= r.readI64(tick) && tick == 3717270;              // current tick
    ok &= r.readVarInt(v32);                               // enchantment seed
    ok &= r.readUnsignedVarInt(uv) && r.readUnsignedVarInt(uv);
    ok &= r.readString(str);
    ok &= r.readBool(b);
    check(ok, "419 tail readable (version/tick)");
    check(r.eof(), "419 byte exact");
}

void testBlockPosVersions() {
    // 1.16（<527）y 是 uvarint；1.19+ y 是 zigzag varint。
    Writer oldW;
    oldW.writeBlockPos(419, {10, 200, -5});
    Reader oldR(oldW.bytes());
    std::array<std::int32_t, 3> got{};
    check(oldR.readBlockPos(419, got) && got[0] == 10 && got[1] == 200 && got[2] == -5,
          "blockpos 419 round trip");
    check(oldR.eof(), "blockpos 419 exact");

    Writer newW;
    newW.writeBlockPos(2225, {-24, 71, -68});
    Reader newR(newW.bytes());
    check(newR.readBlockPos(2225, got) && got[0] == -24 && got[1] == 71 && got[2] == -68,
          "blockpos 2225 round trip");
    check(newR.eof(), "blockpos 2225 exact");
}

} // namespace

int main() {
    testVarIntRoundTrip();
    testZigZag();
    testStrings();
    testTruncated();
    testStartGame419();
    testBlockPosVersions();
    std::printf("core_tests: passed=%d failed=%d\n", gPassed, gFailed);
    return gFailed == 0 ? 0 : 1;
}
