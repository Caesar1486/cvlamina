#pragma once

// 协议读写原语：Bedrock 的 VarInt / VarLong / 字符串 / 原始字节。
// 不依赖 LeviLamina，可以在 Linux 上单独编译跑测试。

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace crossversion::core {

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> data) : mData(data) {}

    [[nodiscard]] bool eof() const { return mOffset >= mData.size(); }
    [[nodiscard]] std::size_t remaining() const { return mData.size() - mOffset; }

    bool readByte(std::uint8_t& out);
    bool readBytes(std::size_t count, std::vector<std::uint8_t>& out);
    bool readUnsignedVarInt(std::uint32_t& out);
    bool readVarInt(std::int32_t& out);
    bool readUnsignedVarLong(std::uint64_t& out);
    bool readVarLong(std::int64_t& out);
    bool readString(std::string& out);

private:
    std::span<const std::uint8_t> mData;
    std::size_t                   mOffset = 0;
};

class Writer {
public:
    void writeByte(std::uint8_t value);
    void writeBytes(std::span<const std::uint8_t> data);
    void writeUnsignedVarInt(std::uint32_t value);
    void writeVarInt(std::int32_t value);
    void writeUnsignedVarLong(std::uint64_t value);
    void writeVarLong(std::int64_t value);
    void writeString(std::string_view value);

    [[nodiscard]] const std::vector<std::uint8_t>& bytes() const { return mData; }
    [[nodiscard]] std::vector<std::uint8_t>        take() { return std::move(mData); }

private:
    std::vector<std::uint8_t> mData;
};

[[nodiscard]] constexpr std::uint32_t zigzagEncode32(std::int32_t value) {
    return (static_cast<std::uint32_t>(value) << 1) ^ static_cast<std::uint32_t>(value >> 31);
}
[[nodiscard]] constexpr std::int32_t zigzagDecode32(std::uint32_t value) {
    return static_cast<std::int32_t>((value >> 1) ^ (~(value & 1) + 1));
}
[[nodiscard]] constexpr std::uint64_t zigzagEncode64(std::int64_t value) {
    return (static_cast<std::uint64_t>(value) << 1) ^ static_cast<std::uint64_t>(value >> 63);
}
[[nodiscard]] constexpr std::int64_t zigzagDecode64(std::uint64_t value) {
    return static_cast<std::int64_t>((value >> 1) ^ (~(value & 1) + 1));
}

} // namespace crossversion::core
