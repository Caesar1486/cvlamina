// 协议原语的单元测试：Linux g++ 直接编译，不需要 LeviLamina。
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "core/Protocol.h"
#include "core/BlockMap.h"
#include "core/StartGame.h"
#include "core/Translate.h"

using namespace cvll::core;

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

    // y=64：1.26.0（924）仍是 unsigned 1 字节，1.26.10（944）起是 zigzag 2 字节。
    Writer beforeW, afterW;
    beforeW.writeBlockPos(924, {10, 64, -5});
    afterW.writeBlockPos(944, {10, 64, -5});
    check(afterW.bytes().size() == beforeW.bytes().size() + 1, "blockpos y threshold at 944");
    Reader beforeR(beforeW.bytes());
    check(beforeR.readBlockPos(924, got) && got[1] == 64 && beforeR.eof(), "blockpos 924 unsigned y");
    Reader afterR(afterW.bytes());
    check(afterR.readBlockPos(944, got) && got[1] == 64 && afterR.eof(), "blockpos 944 zigzag y");
}


void testTranslateLoginChain() {
    TranslateCtx ctx;
    ctx.startGame.spawn = {-24, 70, -68};
    ctx.startGame.tick  = 1000;

    // ---- TextPacket：1.26 -> 1.16 ----
    {
        Writer src;
        src.writeBool(false);
        src.writeByte(0);   // category
        src.writeByte(1);   // T_CHAT
        src.writeString("Steve");
        src.writeString("hello");
        src.writeString("0");
        src.writeString("Android");
        src.writeBool(false);
        auto out = translatePacket("TextPacket", src.bytes(), kSrcVer, kDstVer, ctx);
        check(out.has_value(), "Text translated");
        if (out) {
            Reader r(*out);
            std::uint8_t t = 0; bool needs = true;
            std::string a, b, c, d;
            bool ok = r.readByte(t) && t == 1;
            ok &= r.readBool(needs) && !needs;
            ok &= r.readString(a) && a == "Steve";
            ok &= r.readString(b) && b == "hello";
            ok &= r.readString(c) && c == "0";
            ok &= r.readString(d) && d == "Android";
            check(ok && r.eof(), "Text 1.16 layout");
        }
    }

    // ---- DisconnectPacket ----
    {
        Writer src;
        src.writeVarInt(5);
        src.writeBool(false);
        src.writeString("bye");
        src.writeString("");
        auto out = translatePacket("DisconnectPacket", src.bytes(), kSrcVer, kDstVer, ctx);
        check(out.has_value(), "Disconnect translated");
        if (out) {
            Reader r(*out);
            bool hide = true; std::string msg;
            check(r.readBool(hide) && !hide && r.readString(msg) && msg == "bye" && r.eof(),
                  "Disconnect 1.16 layout");
        }
    }

    // ---- MovePlayerPacket（带 tick） ----
    {
        Writer src;
        src.writeUnsignedVarLong(5);
        src.writeVec3({1.0F, 2.0F, 3.0F});
        src.writeVec3({10.0F, 20.0F, 30.0F});
        src.writeByte(0);
        src.writeBool(true);
        src.writeUnsignedVarLong(0);
        src.writeUnsignedVarLong(777);
        auto out = translatePacket("MovePlayerPacket", src.bytes(), kSrcVer, kDstVer, ctx);
        check(out.has_value(), "MovePlayer translated");
        if (out) {
            Reader r(*out);
            std::uint64_t rid = 0, riding = 0, tick = 0;
            std::array<float, 3> pos{}, rot{};
            std::uint8_t mode = 0; bool og = false;
            bool ok = r.readUnsignedVarLong(rid) && rid == 5;
            ok &= r.readVec3(pos) && r.readVec3(rot);
            ok &= r.readByte(mode) && mode == 0 && r.readBool(og) && og;
            ok &= r.readUnsignedVarLong(riding) && riding == 0;
            ok &= r.readUnsignedVarLong(tick) && tick == 777;
            check(ok && r.eof(), "MovePlayer 419 layout");
        }
    }

    // ---- PlayerAction：丢掉 1.26 的 result_pos ----
    {
        Writer src;
        src.writeUnsignedVarLong(5);
        src.writeVarInt(0); // start_break
        src.writeBlockPos(kSrcVer, {-24, 71, -68});
        src.writeBlockPos(kSrcVer, {0, 0, 0}); // result_pos
        src.writeVarInt(2); // face
        auto out = translatePacket("PlayerActionPacket", src.bytes(), kSrcVer, kDstVer, ctx);
        check(out.has_value(), "PlayerAction translated");
        if (out) {
            Reader r(*out);
            std::uint64_t rid = 0; std::int32_t act = 0, face = 0;
            std::array<std::int32_t, 3> pos{};
            bool ok = r.readUnsignedVarLong(rid) && rid == 5;
            ok &= r.readVarInt(act) && act == 0;
            ok &= r.readBlockPos(kDstVer, pos);
            ok &= r.readVarInt(face) && face == 2;
            check(ok && pos[0] == -24 && pos[1] == 71 && pos[2] == -68 && r.eof(), "PlayerAction 419 layout");
        }
    }

    // ---- UpdateBlock：走过 mapBlockState ----
    {
        TranslateCtx c2 = ctx;
        c2.mapBlockState = [](std::uint32_t) { return 99u; };
        Writer src;
        src.writeBlockPos(kSrcVer, {-24, 71, -68});
        src.writeUnsignedVarInt(12345);
        src.writeUnsignedVarInt(3);
        src.writeUnsignedVarInt(0);
        auto out = translatePacket("UpdateBlockPacket", src.bytes(), kSrcVer, kDstVer, c2);
        check(out.has_value(), "UpdateBlock translated");
        if (out) {
            Reader r(*out);
            std::array<std::int32_t, 3> pos{};
            std::uint32_t block = 0, flags = 0, layer = 0;
            bool ok = r.readBlockPos(kDstVer, pos);
            ok &= r.readUnsignedVarInt(block) && block == 99;
            ok &= r.readUnsignedVarInt(flags) && flags == 3;
            ok &= r.readUnsignedVarInt(layer) && layer == 0;
            check(ok && pos[0] == -24 && pos[1] == 71 && pos[2] == -68 && r.eof(), "UpdateBlock 419 layout");
        }
    }

    // ---- AddItemEntity：ItemV4 -> 旧物品 ----
    {
        TranslateCtx c2 = ctx;
        c2.mapItemId = [](std::uint32_t) { return 2u; };
        Writer src;
        src.writeVarLong(100);
        src.writeUnsignedVarLong(101);
        src.writeI16(999);     // network_id
        src.writeU16(1);       // count
        src.writeVarInt(0);    // meta
        src.writeBool(false);  // has_stack
        src.writeUnsignedVarInt(5); // block_runtime
        src.writeUnsignedVarInt(0); // extra
        src.writeVec3({1.0F, 2.0F, 3.0F});
        src.writeVec3({0.0F, 0.0F, 0.0F});
        src.writeUnsignedVarInt(0); // meta count
        src.writeBool(false);
        auto out = translatePacket("AddItemEntityPacket", src.bytes(), kSrcVer, kDstVer, c2);
        check(out.has_value(), "AddItemEntity translated");
        if (out) {
            Reader r(*out);
            std::int64_t eid = 0; std::uint64_t rid = 0;
            std::int32_t id = 0, aux = 0;
            bool ok = r.readVarLong(eid) && eid == 100;
            ok &= r.readUnsignedVarLong(rid) && rid == 101;
            ok &= r.readVarInt(id) && id == 2;
            ok &= r.readVarInt(aux) && aux == 1; // count=1, damage=0
            std::int16_t nbtLen = 1;
            ok &= r.readI16(nbtLen) && nbtLen == 0;
            check(ok && r.eof() == false, "AddItemEntity 419 head");
        }
    }

    // ---- SetEntityData：legacy 字节只在 1.26 有 ----
    {
        Writer src;
        src.writeUnsignedVarLong(7);
        src.writeUnsignedVarInt(1);
        src.writeUnsignedVarInt(0); // key
        src.writeUnsignedVarInt(2); // type varint
        src.writeByte(0);           // legacy
        src.writeVarInt(5);         // value
        src.writeUnsignedVarInt(0); // props
        src.writeUnsignedVarInt(0); // attrs
        src.writeUnsignedVarLong(50);
        auto out = translatePacket("SetEntityDataPacket", src.bytes(), kSrcVer, kDstVer, ctx);
        check(out.has_value(), "SetEntityData translated");
        if (out) {
            Reader r(*out);
            std::uint32_t rid = 0, n = 0, key = 0, type = 0;
            std::int32_t  val = 0;
            std::int64_t  tick = 0;
            bool ok = r.readUnsignedVarInt(rid) && rid == 7;
            ok &= r.readUnsignedVarInt(n) && n == 1;
            ok &= r.readUnsignedVarInt(key) && key == 0;
            ok &= r.readUnsignedVarInt(type) && type == 2;
            ok &= r.readVarInt(val) && val == 5;
            ok &= r.readVarLong(tick) && tick == 50;
            check(ok && r.eof(), "SetEntityData 419 layout");
        }
    }

    // ---- PlaySound：blockpos 按 419 重编码 ----
    {
        Writer src;
        src.writeString("random.click");
        src.writeBlockPos(kSrcVer, {-24, 71, -68});
        src.writeFloat(1.0F);
        src.writeFloat(0.8F);
        src.writeVarInt(0);      // loop_count
        src.writeBool(false);    // bypass_listener_range_check
        src.writeBool(false);    // server_sound_handle 缺省
        src.writeBool(false);    // playback_position 缺省
        auto out = translatePacket("PlaySoundPacket", src.bytes(), kSrcVer, kDstVer, ctx);
        check(out.has_value(), "PlaySound translated");
        if (out) {
            Reader r(*out);
            std::string s; std::array<std::int32_t, 3> pos{};
            float v = 0, p = 0;
            bool ok = r.readString(s) && s == "random.click";
            ok &= r.readBlockPos(kDstVer, pos);
            ok &= r.readFloat(v) && r.readFloat(p);
            check(ok && pos[1] == 71 && r.eof(), "PlaySound 419 layout");
        }
    }

    // ---- 资源包与 StartGame ----
    {
        auto info = translatePacket("ResourcePacksInfoPacket", {}, kSrcVer, kDstVer, ctx);
        check(info.has_value() && info->size() == 6, "ResourcePacksInfo 422");
        auto stack = translatePacket("ResourcePackStackPacket", {}, kSrcVer, kDstVer, ctx);
        check(stack.has_value() && !stack->empty(), "ResourcePackStack 419");
    }

    check(serverPacketId("TextPacket") == 9 && serverPacketId("StartGamePacket") == 11,
          "packet id lookup");
    check(std::string(packetNameById(19)) == "MovePlayerPacket", "packet name lookup");
}


void testBlockMapAndChunk() {
    check(state116ForName("minecraft:grass_block") == 4140, "state116 grass_block alias");
    check(state116ForName("stone") == 5899, "state116 stone");
    check(state116ForName("no_such_block_xyz") == kState116Fallback, "state116 fallback");
    check(isKnownState116(4140) && !isKnownState116(1), "isKnownState116");

    // 造一个 1.26 的 LevelChunk：1 个 v9 子区块，调色板 2 项
    std::vector<std::uint8_t> sub;
    sub.push_back(1);          // data 开头是子区块个数
    sub.push_back(9);          // 子区块版本
    sub.push_back(1);          // 层数
    sub.push_back(3);          // runtime=1, multi=1
    sub.push_back(4);          // bits
    sub.push_back(2);          // palette n
    for (std::int32_t v : {101, 102}) {
        for (int i = 0; i < 4; ++i) sub.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
    }
    sub.push_back(1);          // words
    for (auto b : {0x11, 0x22, 0x33, 0x44}) sub.push_back(b);
    for (int i = 0; i < 10; ++i) sub.push_back(0x7F); // 10 字节尾巴，补到 256

    Writer src;
    src.writeVarInt(3);
    src.writeVarInt(-2);
    src.writeVarInt(0);
    src.writeUnsignedVarInt(1);
    src.writeBool(false);      // hasLimit
    src.writeBool(false);      // caching
    src.writeUnsignedVarInt(0); // blobs n
    src.writeUnsignedVarInt(static_cast<std::uint32_t>(sub.size()));
    src.writeBytes(sub);
    src.writeBool(false);      // client_biome_update

    TranslateCtx ctx;
    ctx.mapBlockState = [](std::uint32_t rid) -> std::uint32_t {
        if (rid == 101) return 4140;
        if (rid == 102) return 5899;
        return kState116Fallback;
    };
    auto out = translatePacket("LevelChunkPacket", src.bytes(), kSrcVer, kDstVer, ctx);
    check(out.has_value(), "LevelChunk translated");
    if (out) {
        Reader r(*out);
        std::int32_t x = 0, z = 0;
        std::uint32_t subn = 0, dataLen = 0;
        bool caching = true;
        bool ok = r.readVarInt(x) && x == 3;
        ok &= r.readVarInt(z) && z == -2;
        ok &= r.readUnsignedVarInt(subn) && subn == 1;
        ok &= r.readBool(caching) && !caching;
        ok &= r.readUnsignedVarInt(dataLen);
        std::span<const std::uint8_t> data;
        ok &= r.readSpan(dataLen, data);
        check(ok && r.eof(), "LevelChunk 419 frame");

        Reader d(data);
        std::uint8_t count = 0, ver = 0, layers = 0, header = 0, bits = 0;
        std::uint32_t n = 0, words = 0;
        std::int32_t p0 = 0, p1 = 0;
        bool dok = d.readByte(count) && count == 1;
        dok &= d.readByte(ver) && ver == 8;
        dok &= d.readByte(layers) && layers == 1;
        dok &= d.readByte(header) && header == 3;
        dok &= d.readByte(bits) && bits == 4;
        dok &= d.readUnsignedVarInt(n) && n == 2;
        dok &= d.readI32(p0) && p0 == 4140;
        dok &= d.readI32(p1) && p1 == 5899;
        dok &= d.readUnsignedVarInt(words) && words == 1;
        std::span<const std::uint8_t> body;
        dok &= d.readSpan(4, body) && body[0] == 0x11 && body[3] == 0x44;
        std::span<const std::uint8_t> tail;
        dok &= d.readSpan(256, tail) && tail[0] == 0x7F && tail[10] == 0;
        check(dok && d.eof(), "LevelChunk subchunk remapped to v8/1.16");
    }

    // 未知 rid 走 resolveBlock 按坐标采样补 state
    {
        TranslateCtx c3;
        c3.mapBlockState = [](std::uint32_t rid) -> std::uint32_t {
            return rid == 102 ? 5899u : kState116Fallback;
        };
        c3.resolveBlock = [](std::uint32_t rid, std::int32_t cx, std::int32_t cz, std::uint32_t section,
                             std::uint32_t lx, std::uint32_t ly, std::uint32_t lz, std::uint32_t& out) {
            if (rid == 101 && cx == 3 && cz == -2 && section == 0 && lx == 0 && ly == 0 && lz == 0) {
                out = 4140;
                return true;
            }
            return false;
        };
        auto out3 = translatePacket("LevelChunkPacket", src.bytes(), kSrcVer, kDstVer, c3);
        check(out3.has_value(), "LevelChunk resolved frame");
        if (out3) {
            Reader r(*out3);
            std::int32_t x = 0, z = 0;
            std::uint32_t subn = 0, dataLen = 0;
            bool caching = true;
            bool ok = r.readVarInt(x) && r.readVarInt(z) && r.readUnsignedVarInt(subn) && r.readBool(caching);
            ok &= r.readUnsignedVarInt(dataLen) && dataLen > 256;
            std::span<const std::uint8_t> data;
            ok &= r.readSpan(dataLen, data);
            Reader d(data);
            std::uint8_t count = 0, ver = 0, layers = 0, header = 0, bits = 0;
            std::uint32_t n = 0;
            std::int32_t p0 = 0, p1 = 0;
            d.readByte(count);
            d.readByte(ver);
            d.readByte(layers);
            d.readByte(header);
            d.readByte(bits);
            d.readUnsignedVarInt(n);
            ok &= d.readI32(p0) && p0 == 4140;
            ok &= d.readI32(p1) && p1 == 5899;
            check(ok, "LevelChunk unknown rid resolved by coords");
        }
    }

    // 调色板里是 1.16 不认识的 state 时，整块数据作废（返回空 data）
    {
        TranslateCtx bad;
        bad.mapBlockState = [](std::uint32_t) { return 1u; };
        auto out2 = translatePacket("LevelChunkPacket", src.bytes(), kSrcVer, kDstVer, bad);
        check(out2.has_value(), "LevelChunk invalid-state still framed");
        if (out2) {
            Reader r(*out2);
            std::int32_t x = 0, z = 0;
            std::uint32_t subn = 0, dataLen = 99;
            bool caching = false;
            bool ok = r.readVarInt(x) && r.readVarInt(z) && r.readUnsignedVarInt(subn);
            ok &= r.readBool(caching) && r.readUnsignedVarInt(dataLen) && dataLen == 0;
            check(ok, "LevelChunk invalid state -> empty data");
        }
    }
}


void testModernChunkMapping() {
    std::vector<std::uint8_t> sub;
    sub.push_back(24);
    for (int i = 0; i < 24; ++i) {
        sub.push_back(9);
        sub.push_back(1);
        sub.push_back(1);
        sub.push_back(0);
        std::int32_t rid = (i == 5) ? 102 : 101;
        for (int b = 0; b < 4; ++b) sub.push_back(static_cast<std::uint8_t>((rid >> (8 * b)) & 0xFF));
        sub.push_back(0);
    }
    for (auto b : {0x7F, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99}) sub.push_back(b);

    Writer src;
    src.writeVarInt(3);
    src.writeVarInt(-2);
    src.writeVarInt(0);
    src.writeUnsignedVarInt(24);
    src.writeBool(false);
    src.writeBool(false);
    src.writeUnsignedVarInt(0);
    src.writeUnsignedVarInt(static_cast<std::uint32_t>(sub.size()));
    src.writeBytes(sub);
    src.writeBool(false);

    auto makeCtx = [](int expectVer, std::uint32_t* seenSection) {
        TranslateCtx c;
        c.mapBlockStateFor = [](int, std::uint32_t rid) -> std::uint32_t {
            if (rid == 101) return 1234;
            return kUnknownState;
        };
        c.resolveBlockFor = [expectVer, seenSection](int ver, std::uint32_t rid, std::int32_t cx, std::int32_t cz,
                                                     std::uint32_t section, std::uint32_t, std::uint32_t,
                                                     std::uint32_t, std::uint32_t& out) {
            if (ver == expectVer && rid == 102 && cx == 3 && cz == -2 && section == 5) {
                if (seenSection) *seenSection = section;
                out = 7777;
                return true;
            }
            return false;
        };
        return c;
    };

    auto readSection = [](Reader& d, std::uint8_t& ver, std::uint8_t& layers, std::uint8_t& header,
                          std::uint8_t& bits, std::int32_t& pal, std::uint32_t& words) {
        return d.readByte(ver) && d.readByte(layers) && d.readByte(header) && d.readByte(bits) &&
               d.readI32(pal) && d.readUnsignedVarInt(words);
    };

    {
        std::uint32_t seen = 99;
        auto ctx = makeCtx(448, &seen);
        auto out = translatePacket("LevelChunkPacket", src.bytes(), kSrcVer, 448, ctx);
        check(out.has_value(), "modern chunk 448 translated");
        if (out) {
            Reader r(*out);
            std::int32_t x = 0, z = 0;
            std::uint32_t subn = 0, len = 0;
            bool caching = true;
            bool ok = r.readVarInt(x) && x == 3 && r.readVarInt(z) && z == -2;
            ok &= r.readUnsignedVarInt(subn) && subn == 16;
            ok &= r.readBool(caching) && r.readUnsignedVarInt(len);
            std::span<const std::uint8_t> data;
            ok &= r.readSpan(len, data);
            Reader d(data);
            std::uint8_t count = 0;
            ok &= d.readByte(count) && count == 16;
            std::uint8_t ver = 0, layers = 0, header = 0, bits = 0;
            std::int32_t pal = 0;
            std::uint32_t words = 1;
            ok &= readSection(d, ver, layers, header, bits, pal, words);
            ok &= ver == 8 && layers == 1 && header == 1 && bits == 0 && pal == 1234 && words == 0;
            // source 第 5 块(rID 102) 落在输出第 1 个 section
            ok &= readSection(d, ver, layers, header, bits, pal, words) && pal == 7777;
            for (int i = 0; i < 13; ++i) {
                std::uint8_t v = 0, l = 0, h = 0, b = 0;
                std::int32_t pv = 0;
                std::uint32_t w = 1;
                ok &= readSection(d, v, l, h, b, pv, w) && pv == 1234 && w == 0;
            }
            ok &= readSection(d, ver, layers, header, bits, pal, words) && pal == 1234;
            std::span<const std::uint8_t> tail;
            ok &= d.readSpan(256, tail) && tail[0] == 0x7F && tail[1] == 0x11 && tail[10] == 0;
            ok &= d.eof();
            check(ok && seen == 5, "modern chunk 448 trimmed to 16 sections / fallback resolved / tail 256");
        }
    }

    {
        auto ctx = makeCtx(503, nullptr);
        auto out = translatePacket("LevelChunkPacket", src.bytes(), kSrcVer, 503, ctx);
        check(out.has_value(), "modern chunk 503 translated");
        if (out) {
            Reader r(*out);
            std::int32_t x = 0, z = 0;
            std::uint32_t subn = 0, len = 0;
            bool caching = true;
            bool ok = r.readVarInt(x) && r.readVarInt(z) && r.readUnsignedVarInt(subn) && subn == 24;
            ok &= r.readBool(caching) && r.readUnsignedVarInt(len);
            std::span<const std::uint8_t> data;
            ok &= r.readSpan(len, data);
            Reader d(data);
            std::uint8_t count = 0;
            ok &= d.readByte(count) && count == 24;
            for (int i = 0; i < 24; ++i) {
                std::uint8_t ver = 0, layers = 0, header = 0, bits = 0;
                std::int32_t pal = 0;
                std::uint32_t words = 1;
                ok &= readSection(d, ver, layers, header, bits, pal, words);
                std::int32_t expect = i == 5 ? 7777 : 1234;
                ok &= ver == 9 && layers == 1 && header == 1 && bits == 0 && pal == expect && words == 0;
            }
            std::span<const std::uint8_t> tail;
            ok &= d.readSpan(10, tail) && tail[0] == 0x7F && tail[9] == 0x99;
            ok &= d.eof();
            check(ok, "modern chunk 503 keeps 24 v9 sections / mapped states / raw tail");
        }
    }

    {
        TranslateCtx ctx;
        auto out = translatePacket("LevelChunkPacket", src.bytes(), kSrcVer, 2225, ctx);
        check(out.has_value(), "chunk 2225 passthrough");
    }
}

void testProtocol2259Prep() {
    TranslateCtx ctx;
    ctx.startGame.spawn = {0, 64, 0};

    // Text 2259：参数组末尾的 queue 布尔必须吃掉，否则 xuid/platform 读错位。
    {
        Writer src;
        src.writeBool(false);
        src.writeByte(2);
        src.writeByte(3); // POPUP
        src.writeString("%s");
        src.writeUnsignedVarInt(1);
        src.writeString("a");
        src.writeBool(true); // 2259 queue
        src.writeString("1");
        src.writeString("w");
        src.writeBool(false);
        auto out = translatePacket("TextPacket", src.bytes(), 2259, kDstVer, ctx);
        check(out.has_value(), "Text 2259 translated");
        if (out) {
            Reader r(*out);
            std::uint8_t t = 0; bool needs = true; std::string msg, xuid, platform, p;
            std::uint32_t n = 0;
            bool ok = r.readByte(t) && t == 3;
            ok &= r.readBool(needs) && !needs;
            ok &= r.readString(msg) && msg == "%s";
            ok &= r.readUnsignedVarInt(n) && n == 1 && r.readString(p) && p == "a";
            ok &= r.readString(xuid) && xuid == "1";
            ok &= r.readString(platform) && platform == "w";
            check(ok && r.eof(), "Text 2259 -> 419 layout");
        }
    }

    // PlaySound 2259：完整剥离 loop/bypass/handle/playback/delay/attach 六段附加字段。
    {
        Writer src;
        src.writeString("random.click");
        src.writeBlockPos(2259, {1, 64, -2});
        src.writeFloat(0.5F);
        src.writeFloat(1.2F);
        src.writeVarInt(3);
        src.writeBool(true);
        src.writeBool(true);
        src.writeI64(1234567890123LL);
        src.writeBool(true);
        src.writeFloat(0.25F);
        src.writeBool(true);
        src.writeFloat(0.1F);
        src.writeBool(true);
        src.writeUnsignedVarLong(42);
        auto out = translatePacket("PlaySoundPacket", src.bytes(), 2259, kDstVer, ctx);
        check(out.has_value(), "PlaySound 2259 translated");
        if (out) {
            Reader r(*out);
            std::string snd; std::array<std::int32_t, 3> pos{};
            float v = 0, p = 0;
            bool ok = r.readString(snd) && snd == "random.click";
            ok &= r.readBlockPos(kDstVer, pos);
            ok &= r.readFloat(v) && r.readFloat(p);
            check(ok && v == 0.5F && pos[1] == 64 && r.eof(), "PlaySound 2259 -> 419 layout");
        }
    }

    // AddPlayer 2259：骑乘方块多出的 24 字节不能把 device 字段顶歪。
    {
        Writer src;
        for (int i = 0; i < 16; ++i) src.writeByte(1);
        src.writeString("Rider");
        src.writeUnsignedVarLong(77);
        src.writeString("");
        src.writeVec3({1.0F, 64.0F, 2.0F});
        src.writeVec3({0.0F, 0.0F, 0.0F});
        src.writeVec3({0.0F, 0.0F, 0.0F});
        src.writeI16(0); src.writeU16(0); src.writeVarInt(0); src.writeBool(false);
        src.writeUnsignedVarInt(0); src.writeUnsignedVarInt(0); // ItemV4 空手
        src.writeVarInt(0);      // gamemode
        src.writeUnsignedVarInt(0); // meta
        src.writeUnsignedVarInt(0); src.writeUnsignedVarInt(0); // properties
        src.writeI64(123);
        src.writeByte(1); src.writeByte(0);
        src.writeByte(0);        // abilities
        src.writeUnsignedVarInt(0); // links
        src.writeBool(true);     // passenger
        src.writeBlockPos(2259, {2, 64, 3});
        src.writeVec3({0.0F, 1.0F, 0.0F});
        src.writeFloat(0.0F); src.writeFloat(0.0F); src.writeByte(0);
        src.writeI64(12345);     // BlockType u64
        for (int i = 0; i < 16; ++i) src.writeByte(2); // PackUUID
        src.writeString("Android"); src.writeI32(1);
        auto out = translatePacket("AddPlayerPacket", src.bytes(), 2259, kDstVer, ctx);
        check(out.has_value(), "AddPlayer 2259 translated");
        if (out) {
            Reader r(*out);
            std::vector<std::uint8_t> uuid;
            std::string name;
            bool ok = r.readBytes(16, uuid) && r.readString(name) && name == "Rider";
            std::int64_t eid = 0; std::uint64_t rid = 0; std::string chat;
            ok &= r.readVarLong(eid) && eid == 123;
            ok &= r.readUnsignedVarLong(rid) && rid == 77;
            ok &= r.readString(chat);
            check(ok, "AddPlayer 2259 -> 419 head");
        }
    }

    // NetworkSettings 2259：11 字节 -> 419 的 2 字节 compression_threshold。
    {
        Writer src;
        src.writeU16(256);
        src.writeU16(0);
        src.writeBool(true);
        src.writeByte(5);
        src.writeFloat(1.5F);
        src.writeByte(1); // 2259 sctp_profile
        auto out = translatePacket("NetworkSettingsPacket", src.bytes(), 2259, kDstVer, ctx);
        check(out.has_value(), "NetworkSettings 2259 translated");
        if (out) {
            Reader r(*out);
            std::uint16_t threshold = 0;
            check(r.readU16(threshold) && threshold == 256 && r.eof(), "NetworkSettings 2259 -> 419 layout");
        }
    }
}


void testAvailableCommands422() {
    // 1.26（2259）命令表降级到 422：已知参数类型映射，未知类型降级 string。
    Writer src;
    src.writeUnsignedVarInt(1); src.writeString("alpha");          // enum_values
    src.writeUnsignedVarInt(0);                                     // chained_subcommand_values
    src.writeUnsignedVarInt(0);                                     // suffixes
    src.writeUnsignedVarInt(1); src.writeString("e");               // enums
    src.writeUnsignedVarInt(1); src.writeI32(0);                    // lu32 enum value
    src.writeUnsignedVarInt(0);                                     // chained_subcommands
    src.writeUnsignedVarInt(1);                                     // commands
    src.writeString("demo"); src.writeString("desc");
    src.writeU16(0); src.writeString("normal"); src.writeI32(-1);
    src.writeUnsignedVarInt(0);                                     // offsets
    src.writeUnsignedVarInt(1); src.writeBool(false);               // overloads
    src.writeUnsignedVarInt(2);                                     // params
    src.writeString("who"); src.writeU16(8); src.writeU16(0x10); src.writeBool(false); src.writeByte(0);
    src.writeString("extra"); src.writeU16(56); src.writeU16(0x10); src.writeBool(true); src.writeByte(0);
    src.writeUnsignedVarInt(0);                                     // dynamic enums
    src.writeUnsignedVarInt(0);                                     // constraints

    TranslateCtx ctx;
    auto out = translatePacket("AvailableCommandsPacket", src.bytes(), 2259, 422, ctx);
    check(out.has_value(), "AvailableCommands 2259 -> 422 translated");
    if (!out) return;
    Reader r(*out);
    std::uint32_t u = 0; std::string s;
    bool b = false; std::uint8_t b8 = 0; std::uint16_t u16 = 0; std::int32_t i32 = 0;
    bool ok = r.readUnsignedVarInt(u) && u == 1 && r.readString(s) && s == "alpha";
    ok &= r.readUnsignedVarInt(u) && u == 0; // suffixes
    ok &= r.readUnsignedVarInt(u) && u == 1 && r.readString(s) && s == "e";
    ok &= r.readUnsignedVarInt(u) && u == 1 && r.readByte(b8) && b8 == 0; // 1-byte enum value
    ok &= r.readUnsignedVarInt(u) && u == 1 && r.readString(s) && s == "demo" && r.readString(s) && s == "desc";
    ok &= r.readByte(b8) && b8 == 0;          // flags u8
    ok &= r.readByte(b8) && b8 == 0;          // permission normal
    ok &= r.readI32(i32) && i32 == -1;
    ok &= r.readUnsignedVarInt(u) && u == 1; // overload count, chaining omitted
    ok &= r.readUnsignedVarInt(u) && u == 2; // params
    ok &= r.readString(s) && s == "who" && r.readU16(u16) && u16 == 6 && r.readU16(u16) && u16 == 0x10 && r.readByte(b8) && b8 == 0 && r.readByte(b8) && b8 == 0;
    ok &= r.readString(s) && s == "extra" && r.readU16(u16) && u16 == 29 && r.readU16(u16) && u16 == 0x10 && r.readByte(b8) && b8 == 1 && r.readByte(b8) && b8 == 0;
    ok &= r.readUnsignedVarInt(u) && u == 0 && r.readUnsignedVarInt(u) && u == 0;
    check(ok, "AvailableCommands 422 mapped fields");
    check(r.eof(), "AvailableCommands 422 byte exact");
}


void testAvailableCommandsModern() {
    Writer src;
    src.writeUnsignedVarInt(1); src.writeString("alpha");
    src.writeUnsignedVarInt(0);
    src.writeUnsignedVarInt(0);
    src.writeUnsignedVarInt(1); src.writeString("e");
    src.writeUnsignedVarInt(1); src.writeI32(0);
    src.writeUnsignedVarInt(0);
    src.writeUnsignedVarInt(1);
    src.writeString("demo"); src.writeString("desc");
    src.writeU16(0); src.writeString("normal"); src.writeI32(-1);
    src.writeUnsignedVarInt(0);
    src.writeUnsignedVarInt(1); src.writeBool(false);
    src.writeUnsignedVarInt(2);
    src.writeString("who"); src.writeU16(8); src.writeU16(0x10); src.writeBool(false); src.writeByte(0);
    src.writeString("extra"); src.writeU16(56); src.writeU16(0x10); src.writeBool(true); src.writeByte(0);
    src.writeUnsignedVarInt(0);
    src.writeUnsignedVarInt(0);

    struct Case { int dst; std::uint16_t target; std::uint16_t unknownAsString; };
    for (Case c : {Case{428, 6, 32}, Case{503, 7, 38}, Case{582, 8, 44}, Case{1001, 8, 44}}) {
        TranslateCtx ctx;
        auto out = translatePacket("AvailableCommandsPacket", src.bytes(), 2259, c.dst, ctx);
        bool ok = out.has_value();
        if (out) {
            Reader r(*out);
            std::uint32_t u = 0; std::string str; std::uint8_t b8 = 0; std::uint16_t u16 = 0; std::int32_t i32 = 0;
            bool b = false;
            ok &= r.readUnsignedVarInt(u) && u == 1 && r.readString(str) && str == "alpha";
            if (c.dst >= 594) ok &= r.readUnsignedVarInt(u) && u == 0;
            ok &= r.readUnsignedVarInt(u) && u == 0;
            ok &= r.readUnsignedVarInt(u) && u == 1 && r.readString(str) && str == "e";
            if (c.dst >= 898) ok &= r.readUnsignedVarInt(u) && u == 1 && r.readI32(i32) && i32 == 0;
            else ok &= r.readUnsignedVarInt(u) && u == 1 && r.readByte(b8) && b8 == 0;
            if (c.dst >= 594) ok &= r.readUnsignedVarInt(u) && u == 0;
            ok &= r.readUnsignedVarInt(u) && u == 1 && r.readString(str) && str == "demo" &&
                  r.readString(str) && str == "desc";
            if (c.dst >= 448) ok &= r.readU16(u16) && u16 == 0;
            else ok &= r.readByte(b8) && b8 == 0;
            if (c.dst >= 898) ok &= r.readString(str) && str == "normal";
            else ok &= r.readByte(b8) && b8 == 0;
            ok &= r.readI32(i32) && i32 == -1;
            if (c.dst >= 594) ok &= r.readUnsignedVarInt(u) && u == 0;
            ok &= r.readUnsignedVarInt(u) && u == 1;
            if (c.dst >= 594) ok &= r.readBool(b) && !b;
            ok &= r.readUnsignedVarInt(u) && u == 2;
            ok &= r.readString(str) && str == "who" && r.readU16(u16) && u16 == c.target &&
                  r.readU16(u16) && u16 == 0x10 && r.readBool(b) && !b && r.readByte(b8) && b8 == 0;
            ok &= r.readString(str) && str == "extra" && r.readU16(u16) && u16 == c.unknownAsString &&
                  r.readU16(u16) && u16 == 0x10 && r.readBool(b) && b && r.readByte(b8) && b8 == 0;
            ok &= r.readUnsignedVarInt(u) && u == 0 && r.readUnsignedVarInt(u) && u == 0 && r.eof();
        }
        if (!ok) std::fprintf(stderr, "cmd dst %d fail\n", c.dst);
        check(ok, "AvailableCommands modern target value table");
    }
}

void testCommandOutput419() {
    Writer src;
    src.writeString("player");
    src.writeBytes(std::span<const std::uint8_t>(std::array<std::uint8_t,16>{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16}.data(), 16));
    src.writeString("req-1");
    src.writeI64(42);
    src.writeString("lastoutput");
    src.writeI32(1);
    src.writeUnsignedVarInt(1);
    src.writeString("commands.generic.unknown");
    src.writeBool(false);
    src.writeUnsignedVarInt(1);
    src.writeString("foo");
    src.writeBool(false); // 2259 raw_message absent
    src.writeBool(false); // data absent
    TranslateCtx ctx;
    auto out = translatePacket("CommandOutputPacket", src.bytes(), 2259, 419, ctx);
    check(out.has_value(), "CommandOutput 2259 -> 419 translated");
    if (!out) return;
    Reader r(*out);
    std::uint32_t origin = 9, success = 9, n = 9, pc = 9;
    std::span<const std::uint8_t> uuid;
    std::string s, rid, param;
    std::int64_t pid = 0;
    std::uint8_t type = 9;
    bool internal = true;
    bool ok = r.readUnsignedVarInt(origin) && origin == 0;
    ok &= r.readSpan(16, uuid) && uuid.size() == 16 && uuid[0] == 1 && uuid[15] == 16;
    ok &= r.readString(rid) && rid == "req-1";
    ok &= r.readByte(type) && type == 1;
    ok &= r.readUnsignedVarInt(success) && success == 1;
    ok &= r.readUnsignedVarInt(n) && n == 1;
    ok &= r.readBool(internal) && !internal;
    ok &= r.readString(s) && s == "commands.generic.unknown";
    ok &= r.readUnsignedVarInt(pc) && pc == 1;
    ok &= r.readString(param) && param == "foo";
    check(ok, "CommandOutput 419 layout");
    check(r.eof(), "CommandOutput 419 byte exact");
    (void)pid;
}


bool consumeModernStartGame(Reader& r, int ver, std::string& versionOut) {
    auto skipBool = [&]() { bool b = false; return r.readBool(b); };
    auto skipString = [&]() { std::string s; return r.readString(s); };
    std::int64_t i64 = 0; std::int32_t i32 = 0; std::int16_t i16 = 0; std::uint32_t u32 = 0; std::uint64_t u64 = 0;
    std::uint8_t u8 = 0; float f = 0.0F; bool b = false;
    std::array<float, 3> v3{}; std::array<float, 2> v2{}; std::array<std::int32_t, 3> bp{};
    bool ok = true;
    ok &= r.readVarLong(i64); ok &= r.readUnsignedVarLong(u64);
    ok &= r.readVarInt(i32);
    ok &= r.readVec3(v3); ok &= r.readVec2(v2);
    if (ver >= 503) ok &= r.readI64(i64); else ok &= r.readVarInt(i32);
    ok &= r.readI16(i16); ok &= skipString();
    ok &= r.readVarInt(i32); ok &= r.readVarInt(i32); ok &= r.readVarInt(i32);
    if (ver >= 671) ok &= r.readBool(b);
    ok &= r.readVarInt(i32);
    ok &= r.readBlockPos(ver, bp);
    ok &= r.readBool(b);
    if (ver >= 534) {
        if (ver >= 671) ok &= r.readVarInt(i32); else ok &= r.readBool(b);
        if (ver >= 582) { ok &= r.readBool(b); ok &= r.readBool(b); }
        if (ver >= 2225) ok &= r.readByte(u8);
    }
    ok &= r.readVarInt(i32); ok &= r.readVarInt(i32); ok &= r.readBool(b); ok &= skipString();
    ok &= r.readFloat(f); ok &= r.readFloat(f);
    ok &= r.readBool(b); ok &= r.readBool(b); ok &= r.readBool(b);
    ok &= r.readVarInt(i32); ok &= r.readVarInt(i32);
    ok &= r.readBool(b); ok &= r.readBool(b);
    ok &= r.readUnsignedVarInt(u32); ok &= r.readI32(i32);
    ok &= r.readBool(b); ok &= r.readBool(b); ok &= r.readBool(b);
    ok &= r.readVarInt(i32); ok &= r.readI32(i32);
    ok &= r.readBool(b); ok &= r.readBool(b); ok &= r.readBool(b); ok &= r.readBool(b);
    ok &= r.readBool(b); ok &= r.readBool(b); ok &= r.readBool(b); // template / world template / villagers
    if (ver >= 544) { ok &= r.readBool(b); ok &= r.readBool(b); }
    if (ver >= 567) ok &= r.readBool(b);
    ok &= r.readString(versionOut);
    ok &= r.readI32(i32); ok &= r.readI32(i32); ok &= r.readBool(b);
    if (ver >= 465) { ok &= skipString(); ok &= skipString(); }
    ok &= r.readBool(b);
    if (ver >= 544) { ok &= r.readByte(u8); ok &= r.readBool(b); }
    if (ver >= 685 && ver < 924) {
        ok &= skipString(); ok &= skipString(); ok &= skipString();
        if (ver >= 818) ok &= skipString();
    }
    if (ver >= 1001) { ok &= r.readVarInt(i32); ok &= r.readBool(b); }
    ok &= skipString(); ok &= skipString(); ok &= skipString();
    ok &= r.readBool(b);
    if (ver < 818) ok &= r.readVarInt(i32);
    ok &= r.readVarInt(i32); ok &= r.readBool(b); ok &= r.readI64(i64);
    ok &= r.readVarInt(i32); ok &= r.readUnsignedVarInt(u32);
    if (ver < 776) ok &= r.readUnsignedVarInt(u32);
    ok &= skipString(); ok &= r.readBool(b);
    if (ver >= 440) ok &= skipString();
    if (ver >= 527) { ok &= r.skip(3); ok &= r.readI64(i64); ok &= r.skip(16); }
    else if (ver >= 475) { ok &= r.readI64(i64); }
    if (ver >= 544) ok &= r.readBool(b);
    if (ver >= 582) ok &= r.readBool(b);
    if (ver >= 589) ok &= r.readBool(b);
    if (ver >= 827 && ver <= 860) ok &= r.readBool(b);
    if (ver == 1001) ok &= r.readBool(b);
    if (ver >= 924) { ok &= r.readBool(b); ok &= skipString(); ok &= skipString(); ok &= skipString(); ok &= skipString(); }
    return ok;
}

void testStartGameModernVersions() {
    Writer srv;
    srv.writeVarLong(1001);
    srv.writeUnsignedVarLong(2002);
    srv.writeVarInt(5);
    srv.writeVec3({-24.5F, 72.0F, -67.5F});
    srv.writeVec2({90.0F, 0.0F});
    for (int ver : {428, 431, 440, 448, 465, 471, 475, 503, 527, 544, 567, 582, 589, 671, 685, 776, 827, 860, 898, 924, 1001, 2168, 2225, 2259}) {
        TranslateCtx ctx;
        ctx.startGame.spawn = {-24, 70, -68};
        ctx.startGame.tick = 3717270;
        ctx.startGame.version = "ctx";
        auto out = translatePacket("StartGamePacket", srv.bytes(), 2259, ver, ctx);
        check(out.has_value(), "modern StartGame translated");
        if (!out) continue;
        Reader r(*out);
        bool ok = true;
        std::int64_t eid = 0; std::uint64_t rid = 0; std::int32_t gm = -1;
        std::array<float, 3> pos{}; std::array<float, 2> rot{};
        ok &= r.readVarLong(eid) && eid == 1001;
        ok &= r.readUnsignedVarLong(rid) && rid == 2002;
        ok &= r.readVarInt(gm) && gm == 0;
        ok &= r.readVec3(pos) && r.readVec2(rot);
        check(ok, "modern StartGame header");
        if (ver < 475) {
            check(pos[0] == -23.5F && pos[1] == 135.2F && pos[2] == -67.5F, "modern 1.16 pos y+64");
        } else {
            check(pos[0] == -24.5F && pos[1] == 72.0F && pos[2] == -67.5F, "modern 1.18+ pos from server");
        }
        std::string verOut;
        Reader r2(*out);
        bool body = consumeModernStartGame(r2, ver, verOut);
        check(body && r2.eof(), "modern StartGame parse to exact end");
        std::string expect = clientVersionForProtocol(ver);
        if (expect.empty()) expect = "ctx";
        check(verOut == expect, "modern StartGame version label");
    }
}

void testPackBuildersByVersion() {
    for (int ver : {419, 422, 428, 431}) {
        TranslateCtx ctx;
        auto info = translatePacket("ResourcePacksInfoPacket", {}, 2259, ver, ctx);
        check(info.has_value() && info->size() == 6, "packs info 1.16 layout");
        auto stack = translatePacket("ResourcePackStackPacket", {}, 2259, ver, ctx);
        check(stack.has_value(), "pack stack 1.16 exists");
        if (stack) {
            Reader r(*stack);
            bool b = true; std::uint32_t a = 0, c = 0; std::string s; std::int32_t n = 0;
            bool ok = r.readBool(b) && r.readUnsignedVarInt(a) && r.readUnsignedVarInt(c) && r.readString(s) && r.readI32(n) && r.readBool(b);
            check(ok && r.eof() && s == clientVersionForProtocol(ver), "pack stack 1.16 byte exact");
        }
    }
    check(clientVersionForProtocol(419) == "1.16.100", "protocol 419 label");
    check(clientVersionForProtocol(422) == "1.16.201", "protocol 422 label");
    check(clientVersionForProtocol(428) == "1.16.210", "protocol 428 label");
    check(clientVersionForProtocol(431) == "1.16.220", "protocol 431 label");

    for (int ver : {766, 776, 818, 898, 924, 2259}) {
        TranslateCtx ctx;
        auto info = translatePacket("ResourcePacksInfoPacket", {}, 2259, ver, ctx);
        check(info.has_value() && info->size() == (ver >= 818 ? 23u : 22u), "packs info modern layout size");
        if (info) {
            Reader r(*info);
            bool must = true, addons = true, scripts = true, vibr = true;
            std::vector<std::uint8_t> uuid; std::string wver; std::int16_t count = -1;
            bool ok = r.readBool(must) && r.readBool(addons) && r.readBool(scripts);
            if (ver >= 818) ok = ok && r.readBool(vibr);
            ok = ok && r.readBytes(16, uuid) && r.readString(wver) && r.readI16(count);
            bool zero = uuid.size() == 16;
            for (auto b : uuid) if (b != 0) zero = false;
            check(ok && r.eof() && !must && !addons && !scripts && (ver < 818 || !vibr) && zero && wver.empty() && count == 0,
                  "packs info modern layout decode");
        }
        auto stack = translatePacket("ResourcePackStackPacket", {}, 2259, ver, ctx);
        check(stack.has_value(), "pack stack modern exists");
        if (stack && ver >= 898) {
            Reader r(*stack);
            bool b = true; std::uint32_t res = 99; std::string s; std::int32_t n = -1; bool prev = true, ed = true;
            bool ok = r.readBool(b) && r.readUnsignedVarInt(res) && r.readString(s) && r.readI32(n) && r.readBool(prev) && r.readBool(ed);
            check(ok && r.eof() && res == 0 && s == clientVersionForProtocol(ver) && n == 0 && !prev && !ed,
                  "pack stack 898+ single list layout");
        }
    }
}


void testModernPacketLayouts() {
    TranslateCtx ctx;

    // TextPacket：898+ 分组标签布局 -> 419，以及 898 保留 filtered。
    {
        Writer src;
        src.writeBool(false);          // needs_translation
        src.writeByte(1);              // group: chat
        src.writeByte(1);              // type chat
        src.writeString("bob"); src.writeString("hello");
        src.writeString("1"); src.writeString("w");
        src.writeBool(true); src.writeString("filtered");
        auto out = translatePacket("TextPacket", src.bytes(), 2225, 419, ctx);
        check(out.has_value(), "Text 898 -> 419 translated");
        if (out) {
            Reader r(*out);
            std::uint8_t t = 0; bool needs = true; std::string a, b, x, p;
            check(r.readByte(t) && t == 1 && r.readBool(needs) && !needs && r.readString(a) && a == "bob" &&
                  r.readString(b) && b == "hello" && r.readString(x) && x == "1" && r.readString(p) && p == "w" &&
                  r.eof(), "Text 898 -> 419 layout");
        }
        auto modern = translatePacket("TextPacket", src.bytes(), 2225, 898, ctx);
        check(modern.has_value(), "Text 898 -> 898 translated");
        if (modern) {
            Reader r(*modern);
            bool needs = true, hasF = false; std::uint8_t g = 0, t = 0; std::string l, a, b, x, p, f;
            bool ok = r.readBool(needs) && !needs && r.readByte(g) && g == 1;
            for (int i = 0; i < 3; ++i) ok = ok && r.readString(l);
            ok = ok && r.readByte(t) && t == 1 && r.readString(a) && a == "bob" && r.readString(b) && b == "hello";
            ok = ok && r.readString(x) && r.readString(p) && r.readBool(hasF) && hasF && r.readString(f) && f == "filtered";
            check(ok && r.eof(), "Text 898 -> 898 layout");
        }
    }

    // Disconnect 712 的 filtered 字段。
    {
        Writer src;
        src.writeVarInt(1); src.writeBool(false); src.writeString("bye"); src.writeString("filtered");
        auto out = translatePacket("DisconnectPacket", src.bytes(), 2225, 419, ctx);
        check(out.has_value(), "Disconnect 712 -> 419 translated");
        if (out) {
            Reader r(*out); bool hide = true; std::string msg;
            check(r.readBool(hide) && !hide && r.readString(msg) && msg == "bye" && r.eof(), "Disconnect 712 -> 419 layout");
        }
    }

    // Animate 898 u8 动作 + swing/hand。
    {
        Writer src;
        src.writeByte(3); src.writeUnsignedVarLong(5); src.writeFloat(0.5F); src.writeBool(false); src.writeByte(1);
        auto out = translatePacket("AnimatePacket", src.bytes(), 2225, 419, ctx);
        check(out.has_value(), "Animate 924 -> 419 translated");
        if (out) {
            Reader r(*out); std::int32_t action = 0; std::uint64_t rid = 0;
            check(r.readVarInt(action) && action == 3 && r.readUnsignedVarLong(rid) && rid == 5 && r.eof(),
                  "Animate 924 -> 419 layout");
        }
    }

    // EntityMotion 662+ tick。
    {
        Writer src;
        src.writeUnsignedVarLong(7); src.writeVec3({1.0F, 2.0F, 3.0F}); src.writeUnsignedVarLong(99);
        auto out419 = translatePacket("SetEntityMotionPacket", src.bytes(), 2225, 419, ctx);
        check(out419.has_value(), "EntityMotion -> 419");
        if (out419) {
            Reader r(*out419); std::uint64_t rid = 0; std::array<float, 3> v{};
            check(r.readUnsignedVarLong(rid) && rid == 7 && r.readVec3(v) && r.eof(), "EntityMotion -> 419 drops tick");
        }
        auto out662 = translatePacket("SetEntityMotionPacket", src.bytes(), 2225, 662, ctx);
        check(out662.has_value(), "EntityMotion -> 662");
        if (out662) {
            Reader r(*out662); std::uint64_t rid = 0, tick = 0; std::array<float, 3> v{};
            check(r.readUnsignedVarLong(rid) && r.readVec3(v) && r.readUnsignedVarLong(tick) && tick == 99 && r.eof(),
                  "EntityMotion -> 662 keeps tick");
        }
    }

    // MobEffect：2225 tick(uvarlong)+ambient，662 是 u64，818–974 没有 tick。
    {
        Writer src;
        src.writeUnsignedVarLong(3); src.writeByte(1); src.writeVarInt(2); src.writeVarInt(0); src.writeBool(true);
        src.writeVarInt(100); src.writeUnsignedVarLong(77); src.writeBool(true);
        auto out662 = translatePacket("MobEffectPacket", src.bytes(), 2225, 662, ctx);
        check(out662.has_value(), "MobEffect -> 662");
        if (out662) {
            Reader r(*out662); std::uint64_t rid = 0, tick = 0; std::uint8_t ev = 0; std::int32_t e = 0, a = 0, d = 0; bool p = false;
            bool ok = r.readUnsignedVarLong(rid) && r.readByte(ev) && r.readVarInt(e) && r.readVarInt(a) && r.readBool(p) &&
                      r.readVarInt(d) && r.readU64(tick);
            check(ok && tick == 77 && r.eof(), "MobEffect -> 662 layout");
        }
        auto out898 = translatePacket("MobEffectPacket", src.bytes(), 2225, 898, ctx);
        check(out898.has_value(), "MobEffect -> 898");
        if (out898) {
            Reader r(*out898); std::uint64_t rid = 0; std::uint8_t ev = 0; std::int32_t e = 0, a = 0, d = 0; bool p = false;
            bool ok = r.readUnsignedVarLong(rid) && r.readByte(ev) && r.readVarInt(e) && r.readVarInt(a) && r.readBool(p) &&
                      r.readVarInt(d);
            check(ok && r.eof(), "MobEffect -> 898 drops tick");
        }
        auto out975 = translatePacket("MobEffectPacket", src.bytes(), 2225, 975, ctx);
        check(out975.has_value(), "MobEffect -> 975");
        if (out975) {
            Reader r(*out975); std::uint64_t rid = 0, tick = 0; std::uint8_t ev = 0; std::int32_t e = 0, a = 0, d = 0; bool p = false, amb = false;
            bool ok = r.readUnsignedVarLong(rid) && r.readByte(ev) && r.readVarInt(e) && r.readVarInt(a) && r.readBool(p) &&
                      r.readVarInt(d) && r.readUnsignedVarLong(tick) && r.readBool(amb);
            check(ok && tick == 77 && amb && r.eof(), "MobEffect -> 975 keeps tick+ambient");
        }
    }

    // UpdatePlayerGameType 671+ tick。
    {
        Writer src;
        src.writeVarInt(1); src.writeVarLong(5); src.writeVarInt(42);
        auto out419 = translatePacket("UpdatePlayerGameTypePacket", src.bytes(), 2225, 419, ctx);
        auto out671 = translatePacket("UpdatePlayerGameTypePacket", src.bytes(), 2225, 671, ctx);
        check(out419.has_value() && out671.has_value(), "UpdatePlayerGameType translated");
        if (out419) { Reader r(*out419); std::int32_t g = 0, t = 0; std::int64_t id = 0; check(r.readVarInt(g) && r.readVarLong(id) && r.eof(), "UpdatePlayerGameType -> 419 drops tick"); }
        if (out671) { Reader r(*out671); std::int32_t g = 0, t = 0; std::int64_t id = 0; check(r.readVarInt(g) && r.readVarLong(id) && r.readVarInt(t) && t == 42 && r.eof(), "UpdatePlayerGameType -> 671 keeps tick"); }
    }

    // ChunkPublisher 544+ 已发布区块列表。
    {
        Writer src;
        src.writeBlockPos(2225, {1, 64, -2}); src.writeVarInt(4); src.writeU32(1); src.writeVarInt(3); src.writeVarInt(-5);
        auto out419 = translatePacket("NetworkChunkPublisherUpdatePacket", src.bytes(), 2225, 419, ctx);
        auto out898 = translatePacket("NetworkChunkPublisherUpdatePacket", src.bytes(), 2225, 898, ctx);
        check(out419.has_value() && out898.has_value(), "ChunkPublisher translated");
        if (out419) { Reader r(*out419); std::array<std::int32_t, 3> p{}; std::int32_t rad = 0; check(r.readBlockPos(419, p) && r.readVarInt(rad) && rad == 4 && r.eof(), "ChunkPublisher -> 419 drops list"); }
        if (out898) {
            Reader r(*out898); std::array<std::int32_t, 3> p{}; std::int32_t rad = 0, x = 0, z = 0; std::uint32_t n = 0;
            check(r.readBlockPos(898, p) && r.readVarInt(rad) && r.readU32(n) && n == 1 && r.readVarInt(x) && x == 3 && r.readVarInt(z) && z == -5 && r.eof(),
                  "ChunkPublisher -> 898 keeps list");
        }
    }

    // SetEntityData：源 2168+ 才有 legacy 字节；557+ 有 properties。
    {
        Writer src;
        src.writeUnsignedVarLong(1);
        src.writeUnsignedVarInt(1); src.writeUnsignedVarInt(0); src.writeUnsignedVarInt(2); src.writeByte(7); src.writeVarInt(9);
        src.writeUnsignedVarInt(1); src.writeVarInt(2); src.writeVarInt(5);
        src.writeUnsignedVarInt(1); src.writeVarInt(3); src.writeFloat(1.5F);
        src.writeUnsignedVarLong(55);
        auto out419 = translatePacket("SetEntityDataPacket", src.bytes(), 2225, 419, ctx);
        check(out419.has_value(), "SetEntityData -> 419");
        if (out419) {
            Reader r(*out419); std::uint32_t rid = 0, n = 0, k = 0, ty = 0; std::int32_t val = 0; std::int64_t tick = 0;
            bool ok = r.readUnsignedVarInt(rid) && r.readUnsignedVarInt(n) && n == 1 && r.readUnsignedVarInt(k) && r.readUnsignedVarInt(ty) && ty == 2 && r.readVarInt(val) && val == 9 && r.readVarLong(tick) && tick == 55 && r.eof();
            check(ok, "SetEntityData -> 419 drops legacy+properties");
        }
        auto out685 = translatePacket("SetEntityDataPacket", src.bytes(), 2225, 685, ctx);
        check(out685.has_value(), "SetEntityData -> 685");
        if (out685) {
            Reader r(*out685); std::uint64_t rid = 0; std::uint32_t n = 0, k = 0, ty = 0, cnt = 0; std::int32_t idx = 0, val = 0; float fv = 0; std::uint64_t tick = 0;
            bool ok = r.readUnsignedVarLong(rid) && r.readUnsignedVarInt(n) && n == 1 && r.readUnsignedVarInt(k) && r.readUnsignedVarInt(ty) && ty == 2 && r.readVarInt(val) && val == 9;
            ok = ok && r.readUnsignedVarInt(cnt) && cnt == 1 && r.readVarInt(idx) && idx == 2 && r.readVarInt(val) && val == 5;
            ok = ok && r.readUnsignedVarInt(cnt) && cnt == 1 && r.readVarInt(idx) && idx == 3 && r.readFloat(fv) && fv == 1.5F;
            ok = ok && r.readUnsignedVarLong(tick) && tick == 55 && r.eof();
            check(ok, "SetEntityData -> 685 keeps properties");
        }
    }

    // CommandOutput -> 898 现代布局（含 2259 raw_message）。
    {
        Writer src;
        src.writeString("player"); src.writeBytes(std::span<const std::uint8_t>(std::array<std::uint8_t,16>{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16}.data(), 16));
        src.writeString("req-1"); src.writeI64(42); src.writeString("lastoutput"); src.writeI32(1);
        src.writeUnsignedVarInt(1); src.writeString("commands.generic.unknown"); src.writeBool(false);
        src.writeUnsignedVarInt(1); src.writeString("foo"); src.writeBool(true); src.writeString("raw-foo");
        src.writeBool(true); src.writeString("data-x");
        auto out = translatePacket("CommandOutputPacket", src.bytes(), 2259, 2259, ctx);
        check(out.has_value(), "CommandOutput -> 2259 translated");
        if (out) {
            Reader r(*out); std::string origin, req, kind, id, p, raw, data; std::vector<std::uint8_t> uuid; std::int64_t pid = 0; std::uint32_t success = 0, n = 0, params = 0; bool internal = false, hasRaw = false, hasData = false; std::uint32_t u32 = 0;
            bool ok = r.readString(origin) && origin == "player" && r.readBytes(16, uuid) && r.readString(req) && r.readI64(pid) && pid == 42 && r.readString(kind) && kind == "lastoutput" && r.readU32(success) && success == 1 && r.readUnsignedVarInt(n) && n == 1;
            ok = ok && r.readString(id) && id == "commands.generic.unknown" && r.readBool(internal) && !internal && r.readUnsignedVarInt(params) && r.readString(p) && p == "foo";
            ok = ok && r.readBool(hasRaw) && hasRaw && r.readString(raw) && raw == "raw-foo" && r.readBool(hasData) && hasData && r.readString(data) && data == "data-x" && r.eof();
            check(ok, "CommandOutput -> 2259 layout");
        }
    }

    // AddItemEntity：428+ 是 varint 网络 ID 的 Item；419–427 仍是旧 aux 结构。
    {
        Writer src;
        src.writeVarLong(10); src.writeUnsignedVarLong(11);
        src.writeI16(1); src.writeU16(5); src.writeVarInt(2); src.writeBool(false);
        src.writeUnsignedVarInt(0); src.writeUnsignedVarInt(0);
        src.writeVec3({1.0F, 64.0F, 2.0F}); src.writeVec3({0.0F, 0.0F, 0.0F});
        src.writeUnsignedVarInt(0); src.writeBool(false);
        auto out431 = translatePacket("AddItemEntityPacket", src.bytes(), 2225, 431, ctx);
        check(out431.has_value(), "AddItemEntity -> 431 translated");
        if (out431) {
            Reader r(*out431); std::int64_t eid = 0; std::uint64_t rid = 0; std::int32_t item = 0, m = 0; std::uint16_t count = 0; bool hasStack = true; std::int32_t br = 1; std::uint32_t extra = 1; std::array<float,3> pos{}, motion{}; std::uint32_t meta = 1; bool fish = true;
            bool ok = r.readVarLong(eid) && eid == 10 && r.readUnsignedVarLong(rid) && rid == 11 && r.readVarInt(item) && item == 1 && r.readU16(count) && count == 5 && r.readVarInt(m) && m == 2 && r.readBool(hasStack) && !hasStack && r.readVarInt(br) && br == 0 && r.readUnsignedVarInt(extra) && extra == 0 && r.readVec3(pos) && r.readVec3(motion) && r.readUnsignedVarInt(meta) && meta == 0 && r.readBool(fish) && !fish && r.eof();
            check(ok, "AddItemEntity -> 431 Item layout");
        }
        auto out419 = translatePacket("AddItemEntityPacket", src.bytes(), 2225, 419, ctx);
        check(out419.has_value(), "AddItemEntity -> 419 translated");
        if (out419) {
            Reader r(*out419); std::int64_t eid = 0; std::uint64_t rid = 0; std::int32_t item = 0, aux = 0; std::int16_t nbt = 1; std::uint32_t u = 1;
            bool ok = r.readVarLong(eid) && r.readUnsignedVarLong(rid) && r.readVarInt(item) && item == 1 && r.readVarInt(aux) && aux == ((2 << 8) | 5) && r.readI16(nbt) && nbt == 0 && r.readUnsignedVarInt(u) && u == 0 && r.readUnsignedVarInt(u) && u == 0;
            check(ok, "AddItemEntity -> 419 old Item layout");
        }
    }

    // AddPlayer -> 现代目标（900）：abilities 带 vertical_fly_speed、links 带 angular、passenger_of_block 完整保留。
    {
        Writer src;
        for (int i = 0; i < 16; ++i) src.writeByte(3);
        src.writeString("Modern"); src.writeUnsignedVarLong(88); src.writeString("");
        src.writeVec3({1.0F, 70.0F, 2.0F}); src.writeVec3({0.0F, 0.0F, 0.0F}); src.writeVec3({0.0F, 0.0F, 0.0F});
        src.writeI16(0); src.writeU16(0); src.writeVarInt(0); src.writeBool(false); src.writeUnsignedVarInt(0); src.writeUnsignedVarInt(0);
        src.writeVarInt(0);
        src.writeUnsignedVarInt(0); // meta
        src.writeUnsignedVarInt(0); src.writeUnsignedVarInt(0); // properties
        src.writeI64(456); src.writeByte(1); src.writeByte(2);
        src.writeByte(1); // abilities
        src.writeU16(1); src.writeU32(0x7F); src.writeU32(0x7F); src.writeFloat(0.05F); src.writeFloat(1.5F); src.writeFloat(0.1F);
        src.writeUnsignedVarInt(1); // links
        src.writeVarLong(1); src.writeVarLong(2); src.writeByte(3); src.writeBool(true); src.writeBool(false); src.writeFloat(0.5F);
        src.writeBool(true); // passenger_of_block
        src.writeBlockPos(2225, {4, 65, -6}); src.writeVec3({0.0F, 0.5F, 0.0F}); src.writeFloat(15.0F); src.writeFloat(45.0F); src.writeByte(2);
        src.writeString("Android"); src.writeI32(1);
        auto out = translatePacket("AddPlayerPacket", src.bytes(), 2225, 900, ctx);
        check(out.has_value(), "AddPlayer -> 900 translated");
        if (out) {
            Reader r(*out); std::vector<std::uint8_t> uuid; std::string name, chat, dev; std::uint64_t rid = 0; std::array<float,3> pos{}, motion{}, rot{}; std::int32_t item = 9, gm = 9, devOs = 0; std::uint32_t u = 0; std::int64_t eid = 0; std::uint8_t perm = 0, cmd = 0, abl = 0, linkType = 0; std::uint16_t ablType = 0; std::uint32_t allowed = 0, enabled = 0; float fly = 0, vfly = 0, walk = 0, ang = 0; bool imm = false, rider = false; std::int64_t from = 0, to = 0;
            bool ok = r.readBytes(16, uuid) && r.readString(name) && name == "Modern" && r.readUnsignedVarLong(rid) && rid == 88 && r.readString(chat);
            ok = ok && r.readVec3(pos) && r.readVec3(motion) && r.readVec3(rot);
            ok = ok && r.readVarInt(item) && item == 0 && r.readVarInt(gm) && gm == 0 && r.readUnsignedVarInt(u) && u == 0;
            ok = ok && r.readUnsignedVarInt(u) && r.readUnsignedVarInt(u) && r.readI64(eid) && eid == 456 && r.readByte(perm) && r.readByte(cmd);
            ok = ok && r.readByte(abl) && abl == 1 && r.readU16(ablType) && r.readU32(allowed) && r.readU32(enabled) && r.readFloat(fly) && r.readFloat(vfly) && r.readFloat(walk);
            ok = ok && r.readUnsignedVarInt(u) && u == 1 && r.readVarLong(from) && r.readVarLong(to) && r.readByte(linkType) && r.readBool(imm) && r.readBool(rider) && r.readFloat(ang);
            ok = ok && r.readString(dev) && dev == "Android" && r.readI32(devOs) && devOs == 1 && r.eof();
            check(ok && fly == 0.05F && vfly == 1.5F && walk == 0.1F && ang == 0.5F, "AddPlayer -> 900 full layout");
        }
    }
}

} // namespace

int main() {
    testVarIntRoundTrip();
    testZigZag();
    testStrings();
    testTruncated();
    testStartGame419();
    testBlockPosVersions();
    testTranslateLoginChain();
    testBlockMapAndChunk();
    testModernChunkMapping();
    testProtocol2259Prep();
    testAvailableCommands422();
    testAvailableCommandsModern();
    testCommandOutput419();
    testStartGameModernVersions();
    testPackBuildersByVersion();
    testModernPacketLayouts();
    std::printf("core_tests: passed=%d failed=%d\n", gPassed, gFailed);
    return gFailed == 0 ? 0 : 1;
}
