#include "core/Protocol.h"

#include <cstring>

namespace cvll::core {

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

bool Reader::readSpan(std::size_t count, std::span<const std::uint8_t>& out) {
    if (count > remaining()) return false;
    out = mData.subspan(mOffset, count);
    mOffset += count;
    return true;
}

bool Reader::skip(std::size_t count) {
    if (count > remaining()) return false;
    mOffset += count;
    return true;
}

namespace {
template <typename T>
bool readPod(Reader& reader, T& out) {
    std::vector<std::uint8_t> raw;
    if (!reader.readBytes(sizeof(T), raw)) return false;
    std::memcpy(&out, raw.data(), sizeof(T));
    return true;
}
} // namespace

bool Reader::readU32(std::uint32_t& out) { return readPod(*this, out); }
bool Reader::readU64(std::uint64_t& out) { return readPod(*this, out); }

bool Reader::readBool(bool& out) {
    std::uint8_t b = 0;
    if (!readByte(b)) return false;
    out = b != 0;
    return true;
}

bool Reader::readI16(std::int16_t& out) { return readPod(*this, out); }
bool Reader::readU16(std::uint16_t& out) { return readPod(*this, out); }
bool Reader::readI32(std::int32_t& out) { return readPod(*this, out); }
bool Reader::readI64(std::int64_t& out) { return readPod(*this, out); }
bool Reader::readFloat(float& out) { return readPod(*this, out); }

bool Reader::readVec2(std::array<float, 2>& out) {
    return readFloat(out[0]) && readFloat(out[1]);
}

bool Reader::readVec3(std::array<float, 3>& out) {
    return readFloat(out[0]) && readFloat(out[1]) && readFloat(out[2]);
}

bool Reader::readBlockPos(int protocolVersion, std::array<std::int32_t, 3>& out) {
    if (!readVarInt(out[0])) return false;
    if (protocolVersion >= 944) {
        if (!readVarInt(out[1])) return false;
    } else {
        std::uint32_t y = 0;
        if (!readUnsignedVarInt(y)) return false;
        out[1] = static_cast<std::int32_t>(y);
    }
    return readVarInt(out[2]);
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

namespace {
template <typename T>
void writePod(Writer& writer, T const& value) {
    std::uint8_t raw[sizeof(T)];
    std::memcpy(raw, &value, sizeof(T));
    writer.writeBytes(std::span<const std::uint8_t>(raw, sizeof(T)));
}
} // namespace

void Writer::writeBool(bool value) { writeByte(value ? 1 : 0); }
void Writer::writeI16(std::int16_t value) { writePod(*this, value); }
void Writer::writeU16(std::uint16_t value) { writePod(*this, value); }
void Writer::writeU32(std::uint32_t value) { writePod(*this, value); }
void Writer::writeU64(std::uint64_t value) { writePod(*this, value); }

void Writer::writeI32(std::int32_t value) { writePod(*this, value); }
void Writer::writeI64(std::int64_t value) { writePod(*this, value); }
void Writer::writeFloat(float value) { writePod(*this, value); }

void Writer::writeVec2(std::array<float, 2> const& value) {
    writeFloat(value[0]);
    writeFloat(value[1]);
}

void Writer::writeVec3(std::array<float, 3> const& value) {
    writeFloat(value[0]);
    writeFloat(value[1]);
    writeFloat(value[2]);
}

void Writer::writeBlockPos(int protocolVersion, std::array<std::int32_t, 3> const& value) {
    writeVarInt(value[0]);
    if (protocolVersion >= 944) {
        writeVarInt(value[1]);
    } else {
        writeUnsignedVarInt(static_cast<std::uint32_t>(value[1]));
    }
    writeVarInt(value[2]);
}

} // namespace cvll::core
