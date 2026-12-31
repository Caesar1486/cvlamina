#include "mod/Gateway.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "mod/ModState.h"

#ifdef _WIN32
#    include <winsock2.h>
#    include <ws2tcpip.h>
#    define WIN32_LEAN_AND_MEAN
#    include <windows.h>
#    include <cstdlib>
#endif

#ifndef CVLL_BDS_VERSION
#    define CVLL_BDS_VERSION "1.26.60"
#endif
#ifndef CVLL_UPSTREAM_TRANSPORT
#    define CVLL_UPSTREAM_TRANSPORT "nethernet"
#endif

namespace cvll {

#ifdef _WIN32

namespace {

constexpr char const* kGatewayUrl =
    "https://github.com/Caesar1486/crossversion-raknet-gateway/releases/download/v1.1.3/"
    "crossversion-raknet-gateway-1.1.3.zip";

std::atomic<HANDLE> gProcess{nullptr};
std::atomic<bool>   gStarted{false};

std::wstring widen(std::string const& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

std::string narrow(std::wstring const& s) {
    if (s.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len, nullptr, nullptr);
    return out;
}

int runCommand(std::wstring const& cmd) {
    return _wsystem(cmd.c_str());
}

bool udpPortInUse(int port) {
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return false;
    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    bool   used = true;
    if (sock != INVALID_SOCKET) {
        sockaddr_in addr{};
        addr.sin_family      = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port        = htons(static_cast<u_short>(port));
        used                 = bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR;
        closesocket(sock);
    }
    WSACleanup();
    return used;
}

int readServerPortFromProperties() {
    // BDS 的工作目录就是服务端根目录；优先跟随 server.properties 里实际注册的 server-port。
    std::ifstream in("server.properties");
    std::string   line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("server-port=", 0) != 0) continue;
        try {
            int port = std::stoi(line.substr(12));
            if (port > 0 && port < 65536) return port;
        } catch (...) {
        }
    }
    return 19132;
}

int resolveUpstreamPort(ModConfig const& cfg) {
    return cfg.upstreamPort > 0 ? cfg.upstreamPort : readServerPortFromProperties();
}

void writeGatewayConfig(std::filesystem::path const& dir, ModConfig const& cfg) {
    int upstream = resolveUpstreamPort(cfg);
    std::ofstream out(dir / "config.json", std::ios::trunc);
    out << "{\n"
        << "  \"gateway_enabled\": true,\n"
        << "  \"mode\": \"bedrock_relay\",\n"
        << "  \"listen_host\": \"0.0.0.0\",\n"
        << "  \"listen_port\": " << cfg.gatewayPort << ",\n"
        << "  \"upstream_host\": \"127.0.0.1\",\n"
        << "  \"upstream_port\": " << upstream << ",\n"
        << "  \"downstream_version\": \"1.21.20\",\n"
        << "  \"upstream_version\": \"" << CVLL_BDS_VERSION << "\",\n"
        << "  \"upstream_transport\": \"" << CVLL_UPSTREAM_TRANSPORT << "\",\n"
        << "  \"login_protocol\": 712,\n"
        << "  \"auto_restart\": false,\n"
        << "  \"log_file\": \"connections.log\",\n"
        << "  \"verbose\": false,\n"
        << "  \"packet_log\": false\n"
        << "}\n";
}

// 下载网关 zip 并解压到网关目录。返回 proxy.js 是否就位。
bool downloadGateway(std::filesystem::path const& gatewayDir, std::function<void(std::string const&)> const& log) {
    wchar_t tempBuf[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempBuf);
    std::filesystem::path temp(gatewayDir.parent_path() / "gateway_download");
    std::error_code       ec;
    std::filesystem::remove_all(temp, ec);
    std::filesystem::create_directories(temp, ec);

    auto zipPath = temp / "gateway.zip";
    auto srcDir  = temp / "src";

    std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"";
    cmd += L"$ProgressPreference='SilentlyContinue';";
    cmd += L"Invoke-WebRequest -Uri '" + widen(kGatewayUrl) + L"' -OutFile '" + zipPath.wstring() + L"';";
    cmd += L"Expand-Archive -Force -LiteralPath '" + zipPath.wstring() + L"' -DestinationPath '" + srcDir.wstring()
         + L"'\"";
    log("正在下载网关: " + std::string(kGatewayUrl));
    if (runCommand(cmd) != 0) {
        log("网关下载或解压失败（需要能访问 github.com）");
        return false;
    }

    std::filesystem::path proxyDir;
    std::error_code       iterEc;
    for (auto it = std::filesystem::recursive_directory_iterator(srcDir, iterEc);
         it != std::filesystem::recursive_directory_iterator();
         it.increment(iterEc)) {
        if (iterEc) break;
        if (it->is_regular_file() && it->path().filename() == "proxy.js") {
            proxyDir = it->path().parent_path();
            break;
        }
    }
    if (proxyDir.empty()) {
        log("下载的网关包里没有 proxy.js");
        return false;
    }

    std::filesystem::create_directories(gatewayDir, ec);
    std::filesystem::copy(
        proxyDir,
        gatewayDir,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        ec
    );
    std::filesystem::remove_all(temp, ec);
    log("网关源码已解压到 " + narrow(gatewayDir.wstring()));
    return std::filesystem::exists(gatewayDir / "proxy.js", ec);
}

bool installGatewayDeps(std::filesystem::path const& gatewayDir, std::function<void(std::string const&)> const& log) {
    std::error_code ec;
    if (std::filesystem::exists(gatewayDir / "node_modules" / "bedrock-protocol", ec)) return true;

    log("正在安装网关依赖（npm install，首次约 1-2 分钟）");
    std::wstring cmd = L"cmd.exe /c \"cd /d \"" + gatewayDir.wstring()
                     + L"\" && npm install --no-audit --no-fund >> npm.log 2>&1\"";
    if (runCommand(cmd) != 0) {
        log("npm install 失败，看 " + narrow((gatewayDir / "npm.log").wstring()));
        return false;
    }
    return std::filesystem::exists(gatewayDir / "node_modules" / "bedrock-protocol", ec);
}

void spawnGateway(std::filesystem::path const& gatewayDir, std::function<void(std::string const&)> const& log) {
    auto outPath = gatewayDir / "gateway.out";
    HANDLE out = CreateFileW(
        outPath.wstring().c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (out != INVALID_HANDLE_VALUE) SetFilePointer(out, 0, nullptr, FILE_END);

    STARTUPINFOW si{};
    si.cb          = sizeof(si);
    si.dwFlags     = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput  = out == INVALID_HANDLE_VALUE ? nullptr : out;
    si.hStdError   = out == INVALID_HANDLE_VALUE ? nullptr : out;

    PROCESS_INFORMATION pi{};
    std::wstring        cmd = L"node proxy.js";
    std::wstring        cwd = gatewayDir.wstring();
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, cwd.c_str(), &si, &pi);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (!ok) {
        log("拉起网关失败：找不到 node（需要 Node.js 22+）");
        return;
    }
    CloseHandle(pi.hThread);

    Sleep(1000);
    if (WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT) {
        gProcess.store(pi.hProcess);
        auto const& cfg = config();
        log("网关已启动 pid=" + std::to_string(pi.dwProcessId) + "：旧客户端连 " + std::to_string(cfg.gatewayPort)
            + "，上游 127.0.0.1:" + std::to_string(resolveUpstreamPort(cfg)));
    } else {
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        log("网关退出 code=" + std::to_string(code) + "，看 " + narrow(outPath.wstring()));
    }
}

void gatewayWorker(std::filesystem::path gatewayDir, std::function<void(std::string const&)> log) {
    ModConfig const cfg = config();
    if (udpPortInUse(cfg.gatewayPort)) {
        log(std::to_string(cfg.gatewayPort) + " 端口已有服务在监听，不再拉起网关");
        return;
    }
    std::error_code ec;
    // 随 MOD 分发的 gateway_runtime 优先；它支持按客户端实际协议号动态建会话。
    auto runtimeDir = gatewayDir.parent_path() / "gateway_runtime";
    if (std::filesystem::exists(runtimeDir / "proxy.js", ec)) {
        std::filesystem::create_directories(gatewayDir, ec);
        std::filesystem::copy_file(
            runtimeDir / "proxy.js",
            gatewayDir / "proxy.js",
            std::filesystem::copy_options::overwrite_existing,
            ec
        );
        std::error_code pkgEc;
        if (std::filesystem::exists(runtimeDir / "package.json", pkgEc)) {
            std::filesystem::copy_file(
                runtimeDir / "package.json",
                gatewayDir / "package.json",
                std::filesystem::copy_options::overwrite_existing,
                pkgEc
            );
        }
        if (!ec) log("已载入随包网关运行库");
    }
    if (!std::filesystem::exists(gatewayDir / "proxy.js", ec)) {
        if (!downloadGateway(gatewayDir, log)) return;
    }
    if (!installGatewayDeps(gatewayDir, log)) return;
    writeGatewayConfig(gatewayDir, cfg);
    spawnGateway(gatewayDir, log);
}

} // namespace

void startGateway(std::filesystem::path const& gatewayDir, std::function<void(std::string const&)> log) {
    auto const& cfg = config();
    if (!cfg.gatewayAutoLaunch) return;
    bool expected = false;
    if (!gStarted.compare_exchange_strong(expected, true)) return;
    std::thread([gatewayDir, log]() { gatewayWorker(gatewayDir, log); }).detach();
}

void stopGateway() {
    HANDLE h = gProcess.exchange(nullptr);
    if (h) {
        TerminateProcess(h, 0);
        CloseHandle(h);
    }
    gStarted.store(false);
}

#else

void startGateway(std::filesystem::path const&, std::function<void(std::string const&)>) {}
void stopGateway() {}

#endif

} // namespace cvll