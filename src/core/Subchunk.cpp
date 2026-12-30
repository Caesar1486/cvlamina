#include "core/Subchunk.h"

#include "core/BlockMap.h"
#include "core/Protocol.h"

namespace cvll::core {
namespace {

void appendI32Le(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
}

// 从打包位流里找每个调色板项首次出现的位置；没解出位流时全 0。
std::vector<std::uint32_t> firstPositions(std::span<const std::uint8_t> body,
                                          std::uint8_t                   bits,
                                          std::size_t                    paletteSize) {
    std::vector<std::uint32_t> out(paletteSize, 0);
    std::vector<bool>          seen(paletteSize, false);
    if (bits == 0 || paletteSize <= 1) return out;
    std::uint32_t per  = 32 / bits;
    std::uint32_t mask = (1u << bits) - 1u;
    std::uint32_t idx  = 0;
    for (std::size_t off = 0; off + 4 <= body.size() && idx < 4096; off += 4) {
        std::uint32_t word = static_cast<std::uint32_t>(body[off]) | (static_cast<std::uint32_t>(body[off + 1]) << 8) |
                             (static_cast<std::uint32_t>(body[off + 2]) << 16) |
                             (static_cast<std::uint32_t>(body[off + 3]) << 24);
        for (std::uint32_t k = 0; k < per && idx < 4096; ++k, ++idx) {
            std::uint32_t pi = (word >> (k * bits)) & mask;
            if (pi < paletteSize && !seen[pi]) {
                seen[pi] = true;
                out[pi]  = idx;
            }
        }
    }
    return out;
}

} // namespace

namespace {

bool remapChunkV8Impl(std::span<const std::uint8_t>                                data,
                      std::function<std::uint32_t(std::uint32_t)> const&           ridToState,
                      std::uint32_t                                                unknownSentinel,
                      std::uint32_t                                                fallbackState,
                      std::vector<std::uint8_t>&                                   out,
                      BlockResolver const*                                         resolver,
                      bool                                                         pre118,
                      bool                                                         truncateTail256,
                      bool                                                         keepTailAsIs,
                      bool                                                         forceV8) {
    out.clear();
    Reader r(data);
    std::uint8_t count = 0;
    if (!r.readByte(count)) return false;
    std::size_t countPos = out.size();
    out.push_back(0);
    std::uint8_t emitted = 0;

    for (std::uint8_t s = 0; s < count; ++s) {
        std::uint8_t version = 0, layers = 0;
        if (!r.readByte(version) || !r.readByte(layers)) return false;
        if (version != 8 && version != 9) return false;

        std::vector<std::uint8_t> sec;
        std::uint8_t outVersion = forceV8 || (pre118 && version == 9) ? 8 : version;
        if (pre118 && version == 8) outVersion = 8;
        sec.push_back(outVersion);
        sec.push_back(layers);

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

            sec.push_back(header);
            sec.push_back(bits);
            if (runtime) {
                std::vector<std::uint32_t> firstPos;
                if (resolver && multi) firstPos = firstPositions(body, bits, palette.size());
                for (std::size_t pi = 0; pi < palette.size(); ++pi) {
                    std::uint32_t rid   = static_cast<std::uint32_t>(palette[pi]);
                    std::uint32_t state = ridToState(rid);
                    if (state == unknownSentinel && resolver) {
                        std::uint32_t pos = multi && pi < firstPos.size() ? firstPos[pi] : 0;
                        std::uint32_t lx = pos >> 8, lz = (pos >> 4) & 0x0F, ly = pos & 0x0F;
                        std::uint32_t resolved = 0;
                        if ((*resolver)(rid, s, lx, ly, lz, resolved)) state = resolved;
                    }
                    if (state == unknownSentinel) state = fallbackState;
                    palette[pi] = static_cast<std::int32_t>(state);
                }
            }
            if (multi) {
                Writer w;
                w.writeUnsignedVarInt(static_cast<std::uint32_t>(palette.size()));
                sec.insert(sec.end(), w.bytes().begin(), w.bytes().end());
            }
            for (auto v : palette) appendI32Le(sec, static_cast<std::uint32_t>(v));

            Writer w;
            w.writeUnsignedVarInt(words);
            sec.insert(sec.end(), w.bytes().begin(), w.bytes().end());
            sec.insert(sec.end(), body.begin(), body.end());
        }

        if (pre118) {
            if (s < 4 || s >= 20) continue;
            ++emitted;
        } else {
            ++emitted;
        }
        out.insert(out.end(), sec.begin(), sec.end());
    }
    out[countPos] = pre118 ? emitted : count;

    if (truncateTail256) {
        std::size_t tailLen = r.remaining() < 256 ? r.remaining() : 256;
        std::span<const std::uint8_t> tail;
        if (!r.readSpan(tailLen, tail)) return false;
        out.insert(out.end(), tail.begin(), tail.end());
        for (std::size_t i = tailLen; i < 256; ++i) out.push_back(0);
    } else if (keepTailAsIs) {
        std::span<const std::uint8_t> tail;
        if (!r.readSpan(r.remaining(), tail)) return false;
        out.insert(out.end(), tail.begin(), tail.end());
    } else {
        std::size_t tailLen = r.remaining() < 256 ? r.remaining() : 256;
        std::span<const std::uint8_t> tail;
        if (!r.readSpan(tailLen, tail)) return false;
        out.insert(out.end(), tail.begin(), tail.end());
        for (std::size_t i = tailLen; i < 256; ++i) out.push_back(0);
    }
    return true;
}

} // namespace

bool remapChunkV8To116(std::span<const std::uint8_t>                                data,
                       std::function<std::uint32_t(std::uint32_t)> const&           ridToState,
                       std::vector<std::uint8_t>&                                   out,
                       BlockResolver const*                                         resolver) {
    return remapChunkV8Impl(data, ridToState, kState116Fallback, kState116Fallback, out, resolver,
                            false, true, false, true);
}

bool remapChunkV8Modern(std::span<const std::uint8_t>              data,
                        std::function<std::uint32_t(std::uint32_t)> const& ridToState,
                        std::uint32_t                               fallbackState,
                        std::vector<std::uint8_t>&                  out,
                        BlockResolver const*                        resolver,
                        bool                                        pre118) {
    return remapChunkV8Impl(data, ridToState, kUnknownState, fallbackState, out, resolver,
                            pre118, pre118, !pre118, pre118);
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

} // namespace cvll::core