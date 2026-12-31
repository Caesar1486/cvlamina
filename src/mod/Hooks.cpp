// LeviLamina 侧钩子：
//   1. RequestNetworkSettings / Login 里把 1.16 客户端的协议号记成会话，并把包里的
//      mClientNetworkVersion 改回 BDS 自己的协议号，让 1.26 服务端按原流程放行。
//   2. NetworkSystem::send 上把发往这些会话的包翻译成 1.16 布局（单发、群发、广播都走这里）。

#include "mod/Hooks.h"

#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/BlockMap.h"
#include "core/StartGame.h"
#include "core/Translate.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/Bedrock.h"
#include "mc/deps/core/utility/BinaryStream.h"
#include "mc/network/ConnectionRequest.h"
#include "mc/network/NetworkIdentifier.h"
#include "mc/network/NetworkSystem.h"
#include "mc/network/Packet.h"
#include "mc/network/ServerNetworkHandler.h"
#include "mc/network/packet/LoginPacket.h"
#include "mc/network/packet/RequestNetworkSettingsPacket.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/Tick.h"
#include "mod/BlockSampler.h"
#include "mod/ModState.h"
#include "mod/CVLLMod.h"

namespace cvll {
namespace {

using core::kSrcVer;

// 用一个装着翻译后字节的包顶替原包发给 1.16 客户端。
class RawPacket final : public ::Packet {
public:
    RawPacket(::MinecraftPacketIds id, std::string_view name, std::vector<std::uint8_t> data)
    : mId(id),
      mName(name),
      mData(std::move(data)) {}

    [[nodiscard]] ::MinecraftPacketIds getId() const override { return mId; }
    [[nodiscard]] ::std::string_view   getName() const override { return mName; }

    void write(::BinaryStream& stream) const override {
        if (!mData.empty()) {
            stream.write(reinterpret_cast<char const*>(mData.data()), static_cast<uint64>(mData.size()));
        }
    }

    ::Bedrock::Result<void> _read(::ReadOnlyBinaryStream&) override { return {}; }

private:
    ::MinecraftPacketIds      mId;
    std::string_view          mName;
    std::vector<std::uint8_t> mData;
};

int cvllProtocolFromRequest(::ConnectionRequest& req) {
    std::string text = req.toString();
    std::string key = "\"CVLLProtocol\":";
    auto        pos = text.find(key);
    if (pos == std::string::npos) return 0;
    pos += key.size();
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t')) ++pos;
    int value = 0;
    bool any = false;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
        value = value * 10 + (text[pos] - '0');
        any = true;
        ++pos;
    }
    return any ? value : 0;
}

bool translateForSession(std::string const& key, ::Packet const& packet, std::vector<std::uint8_t>& out) {
    int const dstVer = sessionProtocol(key);
    if (dstVer == 0) return false;

    ::BinaryStream stream;
    packet.write(stream);
    auto const& raw = stream.mBuffer;

    core::TranslateCtx ctx;
    ctx.mapBlockState = [](std::uint32_t rid) { return state116ForRuntimeId(rid); };
    ctx.resolveBlock  = [](std::uint32_t rid,
                           std::int32_t  cx,
                           std::int32_t  cz,
                           std::uint32_t section,
                           std::uint32_t lx,
                           std::uint32_t ly,
                           std::uint32_t lz,
                           std::uint32_t& stateOut) {
        return resolveChunkBlock(rid, cx, cz, section, lx, ly, lz, stateOut);
    };
    ctx.mapItemId     = [](std::uint32_t nid) {
        auto legacy = legacyIdForRuntimeId(nid);
        return legacy == core::kUnknownLegacy ? 0u : legacy;
    };
    ctx.mapBlockStateFor = [](int ver, std::uint32_t rid) { return modernStateForRuntimeId(rid, ver); };
    ctx.resolveBlockFor  = [](int ver,
                              std::uint32_t rid,
                              std::int32_t  cx,
                              std::int32_t  cz,
                              std::uint32_t section,
                              std::uint32_t lx,
                              std::uint32_t ly,
                              std::uint32_t lz,
                              std::uint32_t& stateOut) {
        return resolveChunkBlockModern(rid, cx, cz, section, lx, ly, lz, ver, stateOut);
    };
    if (auto level = ll::service::getLevel()) {
        ctx.startGame.tick = static_cast<std::int64_t>(level->getCurrentTick().tickID);
    }
    // spawn：先用 StartGame 头里的玩家位置兜底，下面按包内容再覆盖
    ctx.startGame.version   = core::clientVersionForProtocol(dstVer);
    if (ctx.startGame.version.empty()) ctx.startGame.version = "1.16.201";
    ctx.startGame.levelId   = "Bedrock level";
    ctx.startGame.levelName = "Bedrock level";

    std::string_view name = packet.getName();
    if (name == "StartGamePacket") {
        // 没有服务端 spawn 接口时，用 StartGame 头里的玩家位置向下取整当出生点。
        core::StartGameHeader header;
        if (core::parseStartGameHeader(
                std::span<const std::uint8_t>(reinterpret_cast<std::uint8_t const*>(raw.data()), raw.size()),
                header
            )) {
            ctx.startGame.spawn = {
                static_cast<std::int32_t>(std::floor(header.pos[0])),
                static_cast<std::int32_t>(std::floor(header.pos[1])),
                static_cast<std::int32_t>(std::floor(header.pos[2])),
            };
        }
    }

    auto res = core::translatePacket(
        name,
        std::span<const std::uint8_t>(reinterpret_cast<std::uint8_t const*>(raw.data()), raw.size()),
        kSrcVer,
        dstVer,
        ctx
    );
    if (!res) return false;
    out = std::move(*res);
    return true;
}

} // namespace

// ---------- 入站：记协议号 + 改写协议号 ----------

LL_TYPE_INSTANCE_HOOK(
    CvRequestNetworkSettingsHook,
    ll::memory::HookPriority::Normal,
    ServerNetworkHandler,
    &ServerNetworkHandler::$handle,
    void,
    NetworkIdentifier const&            source,
    RequestNetworkSettingsPacket const& packet
) {
    int proto = packet.mClientNetworkVersion;
    CVLLMod::getInstance().getSelf().getLogger().info(
        "[hook] req_net_settings proto=" + std::to_string(proto) + " range=" + std::to_string(inRange(proto)) +
        " key=" + source.getIPAndPort()
    );
    if (inRange(proto)) {
        // 网关上游握手阶段仍按 1.26 原生布局读 NetworkSettings，不能太早把会话标成旧协议；
        // 等 Login 包到达再登记，从 play_status/StartGame 起才翻译下行包。
        const_cast<RequestNetworkSettingsPacket&>(packet).mClientNetworkVersion = kSrcVer;
    }
    origin(source, packet);
}

LL_TYPE_INSTANCE_HOOK(
    CvLoginHook,
    ll::memory::HookPriority::Normal,
    ServerNetworkHandler,
    &ServerNetworkHandler::$handle,
    void,
    NetworkIdentifier const&        source,
    std::shared_ptr<LoginPacket>    packet
) {
    if (packet) {
        int proto = packet->mClientNetworkVersion;
        int cvllProto = 0;
        if (packet->mConnectionRequest) {
            cvllProto = cvllProtocolFromRequest(*packet->mConnectionRequest);
        }
        CVLLMod::getInstance().getSelf().getLogger().info(
            "[hook] login proto=" + std::to_string(proto) + " range=" + std::to_string(inRange(proto)) +
            " cvll=" + std::to_string(cvllProto) + " key=" + source.getIPAndPort()
        );
        if (inRange(cvllProto)) {
            // 网关以 1.26 原生包登录（ConnectionRequest 已按 1.26 解析完成），
            // 目标旧协议放在 CVLLProtocol 里，仅用于下行翻译。
            rememberSession(source.getIPAndPort(), cvllProto);
        } else if (inRange(proto)) {
            rememberSession(source.getIPAndPort(), proto);
            packet->mClientNetworkVersion = kSrcVer;
        } else if (proto == kSrcVer) {
            forgetSession(source.getIPAndPort());
        }
    }
    origin(source, packet);
}

// ---------- 出站：发往跨版本会话的包翻译后回写 ----------
// NetworkSystem::send 是 BDS 发单包的唯一出口：sendToClient、sendToClients、
// sendBroadcast（含 except 版本）最后都落到这里，按收件人逐包过一遍即可全覆盖。

LL_TYPE_INSTANCE_HOOK(
    CvNetworkSendHook,
    ll::memory::HookPriority::Low,
    NetworkSystem,
    &NetworkSystem::send,
    void,
    NetworkIdentifier const& id,
    Packet const&            packet,
    SubClientId              recipientSubId
) {
    std::string key = id.getIPAndPort();
    std::vector<std::uint8_t> translated;
    if (translateForSession(key, packet, translated)) {
        RawPacket raw(packet.getId(), packet.getName(), std::move(translated));
        origin(id, raw, recipientSubId);
        return;
    }
    origin(id, packet, recipientSubId);
}

void installHooks() {
    CvRequestNetworkSettingsHook::hook();
    CvLoginHook::hook();
    CvNetworkSendHook::hook();
}

void uninstallHooks() {
    CvNetworkSendHook::unhook();
    CvLoginHook::unhook();
    CvRequestNetworkSettingsHook::unhook();
}

} // namespace cvll
