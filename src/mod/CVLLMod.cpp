#include "mod/CVLLMod.h"

#include <filesystem>
#include <fstream>

#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/service/Bedrock.h"
#include "mod/Gateway.h"
#include "mod/Hooks.h"
#include "mod/ModState.h"

namespace cvll {

namespace {

// LL 和 BDS 是绑定发布的：默认 26.60 线对应 BDS 1.26.60。
#ifndef CVLL_BDS_VERSION
#    define CVLL_BDS_VERSION "1.26.60"
#endif
constexpr char const* kTargetLlmLine = "26.x";
constexpr char const* kTargetBds     = CVLL_BDS_VERSION;

bool environmentReady() { return static_cast<bool>(ll::service::getLevel()); }

int findInt(std::string const& text, std::string_view key, int fallback) {
    auto pos = text.find("\"" + std::string(key) + "\"");
    if (pos == std::string::npos) return fallback;
    pos = text.find(':', pos);
    if (pos == std::string::npos) return fallback;
    ++pos;
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t')) ++pos;
    bool neg = pos < text.size() && text[pos] == '-';
    if (neg) ++pos;
    int value = 0;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
        value = value * 10 + (text[pos] - '0');
        ++pos;
    }
    return neg ? -value : value;
}

bool findBool(std::string const& text, std::string_view key, bool fallback) {
    auto pos = text.find("\"" + std::string(key) + "\"");
    if (pos == std::string::npos) return fallback;
    pos = text.find(':', pos);
    if (pos == std::string::npos) return fallback;
    auto t = text.find("true", pos);
    auto f = text.find("false", pos);
    if (t == std::string::npos && f == std::string::npos) return fallback;
    return t != std::string::npos && (f == std::string::npos || t < f);
}

void loadConfig(std::filesystem::path const& path) {
    std::ifstream in(path);
    if (!in) return;
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ModConfig cfg;
    ModConfig cur = cvll::config();
    cfg.minProtocol = findInt(text, "min_protocol", cur.minProtocol);
    cfg.maxProtocol = findInt(text, "max_protocol", cur.maxProtocol);
    cfg.gatewayPort = findInt(text, "gateway_listen_port", cur.gatewayPort);
    cfg.upstreamPort = findInt(text, "upstream_port", cur.upstreamPort);
    cfg.enabled = findBool(text, "enabled", cur.enabled);
    cfg.gatewayAutoLaunch = findBool(text, "gateway_auto_launch", cur.gatewayAutoLaunch);
    // 旧版默认配置只放到 431（1.16.220），升级后自动放开到 1.26 以前的全部旧协议。
    if (cfg.minProtocol == 419 && (cfg.maxProtocol == 431 || cfg.maxProtocol == 2224)) cfg.maxProtocol = 2259;
    cvll::setConfig(cfg);
}

} // namespace

CVLLMod& CVLLMod::getInstance() {
    static CVLLMod instance;
    return instance;
}

bool CVLLMod::load() {
    auto& logger = getSelf().getLogger();

    // 首次运行时写一份空配置占位；后续配置项在实现里陆续加。
    auto configDir  = getSelf().getConfigDir();
    auto configPath = configDir / "config.json";
    std::error_code ec;
    std::filesystem::create_directories(configDir, ec);
    if (!std::filesystem::exists(configPath, ec)) {
        std::ofstream out(configPath);
        out << "{\n"
            << "  \"enabled\": true,\n"
            << "  \"min_protocol\": 419,\n"
            << "  \"max_protocol\": 2259,\n"
            << "  \"gateway_auto_launch\": true,\n"
            << "  \"gateway_listen_port\": 19140,\n"
            << "  \"upstream_port\": 0\n"
            << "}\n";
    }
    loadConfig(configPath);

    logger.info(std::string{"CVLL 已载入，目标 LL "} + kTargetLlmLine + " / BDS " + kTargetBds);
    return true;
}

bool CVLLMod::enable() {
    auto& logger = getSelf().getLogger();
    if (!environmentReady()) {
        logger.error(std::string{"未检测到服务器世界，拒绝启用。需要 LL "} + kTargetLlmLine + " / BDS " + kTargetBds);
        return false;
    }
    auto const& cfg = cvll::config();
    if (!cfg.enabled) {
        logger.info("配置里 enabled=false，CVLL 不挂钩子");
        return true;
    }
    installHooks();
    logger.info("CVLL 已启用：协议区间 " + std::to_string(cfg.minProtocol) + " - " +
                std::to_string(cfg.maxProtocol) + "，钩子已挂上");

    auto gatewayDir = getSelf().getModDir() / "gateway";
    auto log = [](std::string const& msg) {
        CVLLMod::getInstance().getSelf().getLogger().info("[gateway] " + msg);
    };
    startGateway(gatewayDir, log);
    return true;
}

bool CVLLMod::disable() {
    stopGateway();
    uninstallHooks();
    getSelf().getLogger().info("CVLL 已停用");
    return true;
}

} // namespace cvll

LL_REGISTER_MOD(cvll::CVLLMod, cvll::CVLLMod::getInstance());
