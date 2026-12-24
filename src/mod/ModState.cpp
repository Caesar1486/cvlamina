#include "mod/ModState.h"

#include <mutex>
#include <unordered_map>

namespace crossversion {

namespace {

std::mutex                    gMutex;
ModConfig                     gConfig;
std::unordered_map<std::string, int> gSessions;

} // namespace

ModConfig const& config() { return gConfig; }
void             setConfig(ModConfig cfg) { gConfig = cfg; }

bool inRange(int protocol) {
    auto const& c = gConfig;
    return c.enabled && protocol >= c.minProtocol && protocol <= c.maxProtocol;
}

void rememberSession(std::string const& key, int protocol) {
    std::lock_guard lock(gMutex);
    gSessions[key] = protocol;
}

bool isSession(std::string const& key) {
    std::lock_guard lock(gMutex);
    return gSessions.find(key) != gSessions.end();
}

int sessionProtocol(std::string const& key) {
    std::lock_guard lock(gMutex);
    auto it = gSessions.find(key);
    return it == gSessions.end() ? 0 : it->second;
}

void forgetSession(std::string const& key) {
    std::lock_guard lock(gMutex);
    gSessions.erase(key);
}

} // namespace crossversion