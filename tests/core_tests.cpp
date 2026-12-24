// 协议原语的单元测试：Linux g++ 直接编译，不需要 LeviLamina。
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "core/Protocol.h"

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

} // namespace

int main() {
    testVarIntRoundTrip();
    testZigZag();
    testStrings();
    testTruncated();
    std::printf("core_tests: passed=%d failed=%d\n", gPassed, gFailed);
    return gFailed == 0 ? 0 : 1;
}
