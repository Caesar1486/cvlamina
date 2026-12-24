#include "core/Protocol.h"

namespace crossversion::core {

bool Reader::readByte(std::uint8_t& out) {
    if (mOffset >= mData.size()) return false;
    out = mData[mOffset++];
    return true;
}

bool Reader::readBytes(std::size_t count, std::vector<std::uint8_t>& out) {
    if (count > remaining()) return false;
    out.assign(mData.begin() + static_cast<std::ptrdiff_t>(mOffset),
               mData.begin() + static_cast<std::ptrdiff_t>(mOffset + count));
    mOffset += count;
    return true;
}

bool Reader::readUnsignedVarInt(std::uint32_t& out) {
    std::uint32_t value = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        std::uint8_t byte = 0;
        if (!readByte(byte)) return false;
        value |= static_cast<std::uint32_t>(byte & 0x7F) << shift;
        if ((byte & 0x80) == 0) {
            out = value;
            return true;
        }
    }
    return false; // 超过 5 字节
}

bool Reader::readVarInt(std::int32_t& out) {
    std::uint32_t raw = 0;
    if (!readUnsignedVarInt(raw)) return false;
    out = zigzagDecode32(raw);
    return true;
}

bool Reader::readUnsignedVarLong(std::uint64_t& out) {
    std::uint64_t value = 0;
    for (int shift = 0; shift < 70; shift += 7) {
        std::uint8_t byte = 0;
        if (!readByte(byte)) return false;
        value |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
        if ((byte & 0x80) == 0) {
            out = value;
            return true;
        }
    }
    return false;
}

bool Reader::readVarLong(std::int64_t& out) {
    std::uint64_t raw = 0;
    if (!readUnsignedVarLong(raw)) return false;
    out = zigzagDecode64(raw);
    return true;
}

bool Reader::readString(std::string& out) {
    std::uint32_t length = 0;
    if (!readUnsignedVarInt(length)) return false;
    if (length > remaining()) return false;
    out.assign(reinterpret_cast<char const*>(mData.data() + mOffset), length);
    mOffset += length;
    return true;
}

void Writer::writeByte(std::uint8_t value) { mData.push_back(value); }

void Writer::writeBytes(std::span<const std::uint8_t> data) {
    mData.insert(mData.end(), data.begin(), data.end());
}

void Writer::writeUnsignedVarInt(std::uint32_t value) {
    while (value >= 0x80) {
        mData.push_back(static_cast<std::uint8_t>((value & 0x7F) | 0x80));
        value >>= 7;
    }
    mData.push_back(static_cast<std::uint8_t>(value));
}

void Writer::writeVarInt(std::int32_t value) { writeUnsignedVarInt(zigzagEncode32(value)); }

void Writer::writeUnsignedVarLong(std::uint64_t value) {
    while (value >= 0x80) {
        mData.push_back(static_cast<std::uint8_t>((value & 0x7F) | 0x80));
        value >>= 7;
    }
    mData.push_back(static_cast<std::uint8_t>(value));
}

void Writer::writeVarLong(std::int64_t value) { writeUnsignedVarLong(zigzagEncode64(value)); }

void Writer::writeString(std::string_view value) {
    writeUnsignedVarInt(static_cast<std::uint32_t>(value.size()));
    mData.insert(mData.end(), value.begin(), value.end());
}

} // namespace crossversion::core
