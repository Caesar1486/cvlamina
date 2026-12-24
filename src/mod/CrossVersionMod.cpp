#include "mod/CrossVersionMod.h"

#include <filesystem>
#include <fstream>

#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/service/Bedrock.h"

namespace crossversion {

namespace {

// LL 和 BDS 是绑定发布的：26.60 线对应 BDS 1.26.60。
constexpr char const* kTargetLlmLine = "26.60.x";
constexpr char const* kTargetBds     = "1.26.60";

bool environmentReady() { return static_cast<bool>(ll::service::getLevel()); }

} // namespace

CrossVersionMod& CrossVersionMod::getInstance() {
    static CrossVersionMod instance;
    return instance;
}

bool CrossVersionMod::load() {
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
            << "  \"min_protocol\": 291,\n"
            << "  \"max_protocol\": 2259\n"
            << "}\n";
    }

    logger.info(std::string{"CrossVersion 已载入，目标 LL "} + kTargetLlmLine + " / BDS " + kTargetBds);
    return true;
}

bool CrossVersionMod::enable() {
    auto& logger = getSelf().getLogger();
    if (!environmentReady()) {
        logger.error(std::string{"未检测到服务器世界，拒绝启用。需要 LL "} + kTargetLlmLine + " / BDS " + kTargetBds);
        return false;
    }
    logger.info("CrossVersion 已启用（0.1.0 骨架：协议翻译层尚未接入）");
    return true;
}

bool CrossVersionMod::disable() {
    getSelf().getLogger().info("CrossVersion 已停用");
    return true;
}

} // namespace crossversion

LL_REGISTER_MOD(crossversion::CrossVersionMod, crossversion::CrossVersionMod::getInstance());
