-- CVLL · LeviLamina native mod
-- xmake 参数对齐官方模板 LiteLDev/levilamina-mod-template（2026-11）。
add_rules("mode.debug", "mode.release")

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

option("target_type")
    set_default("server")
    set_values("server", "client")
option_end()

local ll_version = os.getenv("CVLL_LL_VERSION") or "26.60.14"
add_requires("levilamina " .. ll_version, {configs = {target_type = get_config("target_type")}})
add_requires("levibuildscript")

if not has_config("vs_runtime") then
    set_runtimes("MD")
end

target("CVLL")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker", {modVersion = "0.4.2"})
    if is_plat("windows") then
        add_defines("NOMINMAX", "UNICODE", "_HAS_CXX23=1")
        add_defines("LL_MEMORY_OPERATORS")
        local bds_ver = os.getenv("CVLL_BDS_VERSION") or "1.26.60"
        local gw_ver = os.getenv("CVLL_GATEWAY_VERSION") or bds_ver
        local src_proto = os.getenv("CVLL_SRC_PROTOCOL") or "2225"
        local upstream_transport = os.getenv("CVLL_UPSTREAM_TRANSPORT") or "nethernet"
        add_defines(string.format('CVLL_BDS_VERSION="%s"', gw_ver))
        add_defines(string.format('CVLL_UPSTREAM_TRANSPORT="%s"', upstream_transport))
        add_defines("CVLL_SRC_PROTOCOL=" .. src_proto)
        set_exceptions("none")
        add_cxflags("/EHa", "/utf-8", "/W4", "/w44265", "/w44289", "/w44296", "/w45263",
                    "/w44738", "/w45204")
        set_toolchains("clang-cl")
        add_syslinks("ws2_32")
    end
    add_packages("levilamina")
    set_kind("shared")
    set_languages("c++20")
    set_symbols("debug")
    add_headerfiles("src/**.h")
    add_files("src/**.cpp")
    add_includedirs("src")
