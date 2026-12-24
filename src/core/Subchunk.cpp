#include "core/Subchunk.h"

#include "core/BlockMap.h"
#include "core/Protocol.h"

namespace crossversion::core {
namespace {

void appendI32Le(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
}

} // namespace

bool remapChunkV8To116(std::span<const std::uint8_t>                                data,
                       std::function<std::uint32_t(std::uint32_t)> const&           ridToState,
                       std::vector<std::uint8_t>&                                   out) {
    out.clear();
    Reader r(data);
    std::uint8_t count = 0;
    if (!r.readByte(count)) return false;
    out.push_back(count);

    for (std::uint8_t s = 0; s < count; ++s) {
        std::uint8_t version = 0, layers = 0;
        if (!r.readByte(version) || !r.readByte(layers)) return false;
        if (version != 8 && version != 9) return false;
        out.push_back(version == 9 ? 8 : version);
        out.push_back(layers);

        for (std::uint8_t l = 0; l < layers; ++l) {
            std::uint8_t header = 0, bits = 0;
            if (!r.readByte(header) || !r.readByte(bits)) return false;
            bool runtime = (header & 1) != 0;
            bool multi   = ((header >> 1) & 1) != 0;

            std::vector<std::int32_t> palette;
            if (multi) {
                std::uint32_t n = 0;
                if (!r.readUnsignedVarInt(n)) return false;
                palette.resize(n);
                for (auto& v : palette)
                    if (!r.readI32(v)) return false;
            } else {
                std::int32_t v = 0;
                if (!r.readI32(v)) return false;
                palette.push_back(v);
            }

            std::uint32_t words = 0;
            if (!r.readUnsignedVarInt(words)) return false;
            std::span<const std::uint8_t> body;
            if (!r.readSpan(static_cast<std::size_t>(words) * 4, body)) return false;

            out.push_back(header);
            out.push_back(bits);
            if (runtime)
                for (auto& v : palette) v = static_cast<std::int32_t>(ridToState(static_cast<std::uint32_t>(v)));
            if (multi) {
                Writer w;
                w.writeUnsignedVarInt(static_cast<std::uint32_t>(palette.size()));
                out.insert(out.end(), w.bytes().begin(), w.bytes().end());
            }
            for (auto v : palette) appendI32Le(out, static_cast<std::uint32_t>(v));

            Writer w;
            w.writeUnsignedVarInt(words);
            out.insert(out.end(), w.bytes().begin(), w.bytes().end());
            out.insert(out.end(), body.begin(), body.end());
        }
    }

    // 1.16 只认 256 字节生物群系
    std::size_t tailLen = r.remaining() < 256 ? r.remaining() : 256;
    std::span<const std::uint8_t> tail;
    if (!r.readSpan(tailLen, tail)) return false;
    out.insert(out.end(), tail.begin(), tail.end());
    for (std::size_t i = tailLen; i < 256; ++i) out.push_back(0);
    return true;
}

bool validV8States116(std::span<const std::uint8_t> data, std::function<bool(std::uint32_t)> const& isKnown) {
    Reader r(data);
    std::uint8_t count = 0;
    if (!r.readByte(count)) return false;
    for (std::uint8_t s = 0; s < count; ++s) {
        std::uint8_t version = 0, layers = 0;
        if (!r.readByte(version) || !r.readByte(layers)) return false;
        if (version != 8 && version != 9) return false;
        for (std::uint8_t l = 0; l < layers; ++l) {
            std::uint8_t header = 0, bits = 0;
            if (!r.readByte(header) || !r.readByte(bits)) return false;
            bool multi = ((header >> 1) & 1) != 0;
            std::uint32_t n = 1;
            if (multi && !r.readUnsignedVarInt(n)) return false;
            for (std::uint32_t i = 0; i < n; ++i) {
                std::int32_t v = 0;
                if (!r.readI32(v)) return false;
                if (!isKnown(static_cast<std::uint32_t>(v))) return false;
            }
            std::uint32_t words = 0;
            if (!r.readUnsignedVarInt(words) || !r.skip(static_cast<std::size_t>(words) * 4)) return false;
        }
    }
    return true;
}

} // namespace crossversion::core