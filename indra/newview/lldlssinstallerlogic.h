/**
 * @file lldlssinstallerlogic.h
 * @brief Pure C++17 logic for the in-viewer DLSS Easy Setup installer (zero LL/Vulkan/Win32 deps).
 *
 * Covers state enums, Git LFS pointer detection, safe GitHub URL construction and path validation,
 * the pinned NVIDIA DLSS SDK release (fixed per-platform file list with sizes and SHA-256) and its
 * verification verdicts, distro compiler install hints, Linux/Windows compiler command builders,
 * and UI button visibility policy.
 *
 * Option B legal invariant: Slipstream NEVER embeds or ships NVIDIA DLSS SDK code, headers, or
 * binaries. Only Slipstream's MIT-licensed contrib/ngxshim sources and Apache-2.0 Khronos Vulkan
 * headers are staged with the viewer.
 */
#ifndef LL_LLDLSSINSTALLERLOGIC_H
#define LL_LLDLSSINSTALLERLOGIC_H

#include "vkgfx/llvkdlssdetect.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace lldlss
{

enum class Phase
{
    Idle,
    CheckingPrereqs,
    Downloading,
    Compiling,
    Installing,
    Done,
    Failed,
    Cancelled
};

enum class PrereqStatus
{
    Ready,
    FlatpakSandbox,
    MissingCompiler,
    UnsupportedArch,
    MissingShimSource
};

inline bool isPhaseActive(Phase p)
{
    switch (p)
    {
    case Phase::CheckingPrereqs:
    case Phase::Downloading:
    case Phase::Compiling:
    case Phase::Installing:
        return true;
    default:
        return false;
    }
}

// Canonical allowlist of Slipstream's own MIT-licensed shim source files staged into <app_dir>/dlss_shim/.
inline constexpr std::array<std::string_view, 8> kStagedMitShimFiles = {
    "LICENSE",
    "CMakeLists.txt",
    "include/slipstream_ngx.h",
    "src/slipstream_ngx.cpp",
    "src/fg_caps.h",
    "src/gpu_scheduling.h",
    "src/last_error.h",
    "src/exports.map"
};

// Detects a Git LFS pointer text payload so it is NEVER silently installed as a binary library.
inline bool isLfsPointer(std::string_view data)
{
    constexpr std::string_view kPrefix = "version https://git-lfs.github.com/spec/v1";
    // Strip optional UTF-8 BOM.
    if (data.size() >= 3 && static_cast<unsigned char>(data[0]) == 0xEF
        && static_cast<unsigned char>(data[1]) == 0xBB
        && static_cast<unsigned char>(data[2]) == 0xBF)
    {
        data.remove_prefix(3);
    }
    return data.size() >= kPrefix.size() && data.substr(0, kPrefix.size()) == kPrefix;
}

inline bool isSafeBasename(std::string_view name)
{
    if (name.empty() || name == "." || name == "..")
    {
        return false;
    }
    if (name.find("..") != std::string_view::npos)
    {
        return false;
    }
    for (char ch : name)
    {
        const unsigned char uc = static_cast<unsigned char>(ch);
        const bool ok = std::isalnum(uc) != 0 || ch == '_' || ch == '-' || ch == '.';
        if (!ok)
        {
            return false;
        }
    }
    return true;
}

inline bool isSafeRepoRef(std::string_view ref)
{
    if (ref.empty() || ref.front() == '/' || ref.back() == '/' || ref.front() == '.' || ref.back() == '.')
    {
        return false;
    }
    if (ref.find("..") != std::string_view::npos || ref.find("//") != std::string_view::npos)
    {
        return false;
    }
    for (char ch : ref)
    {
        const unsigned char uc = static_cast<unsigned char>(ch);
        const bool ok = std::isalnum(uc) != 0 || ch == '_' || ch == '-' || ch == '.' || ch == '/';
        if (!ok)
        {
            return false;
        }
    }
    return true;
}

inline bool isSafeRepoPath(std::string_view path)
{
    if (path.empty() || path.front() == '/' || path.back() == '/')
    {
        return false;
    }
    size_t pos = 0;
    while (pos <= path.size())
    {
        const size_t slash = path.find('/', pos);
        const std::string_view seg = (slash == std::string_view::npos)
            ? path.substr(pos)
            : path.substr(pos, slash - pos);
        if (!isSafeBasename(seg))
        {
            return false;
        }
        if (slash == std::string_view::npos)
        {
            break;
        }
        pos = slash + 1;
    }
    return true;
}

inline std::string githubRawUrl(std::string_view ref, std::string_view path)
{
    if (!isSafeRepoRef(ref) || !isSafeRepoPath(path))
    {
        return {};
    }
    std::string out = "https://raw.githubusercontent.com/NVIDIA/DLSS/";
    out.append(ref.data(), ref.size());
    out.push_back('/');
    out.append(path.data(), path.size());
    return out;
}

inline std::string githubMediaUrl(std::string_view ref, std::string_view path)
{
    if (!isSafeRepoRef(ref) || !isSafeRepoPath(path))
    {
        return {};
    }
    std::string out = "https://media.githubusercontent.com/media/NVIDIA/DLSS/";
    out.append(ref.data(), ref.size());
    out.push_back('/');
    out.append(path.data(), path.size());
    return out;
}

namespace detail
{
inline std::string toLowerAscii(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (char ch : s)
    {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

inline bool tokenListContains(std::string_view text, std::string_view token)
{
    size_t pos = 0;
    while (pos < text.size())
    {
        while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '"' || text[pos] == '\''))
        {
            ++pos;
        }
        const size_t start = pos;
        while (pos < text.size() && text[pos] != ' ' && text[pos] != '\t' && text[pos] != '"' && text[pos] != '\'')
        {
            ++pos;
        }
        if (pos > start && text.substr(start, pos - start) == token)
        {
            return true;
        }
    }
    return false;
}
} // namespace detail

inline std::string sanitizeSdkVersion(std::string_view version)
{
    if (version.empty())
    {
        return "unknown";
    }
    // Strip leading 'v' or 'V' if passed from a release tag like "v310.9.16".
    if ((version.front() == 'v' || version.front() == 'V') && version.size() > 1
        && std::isdigit(static_cast<unsigned char>(version[1])) != 0)
    {
        version.remove_prefix(1);
    }
    for (char ch : version)
    {
        const unsigned char uc = static_cast<unsigned char>(ch);
        if (std::isalnum(uc) == 0 && ch != '.' && ch != '_' && ch != '-')
        {
            return "unknown";
        }
    }
    return std::string(version);
}

// ---- The pinned NVIDIA DLSS SDK release ---------------------------------------------------------
// The installer downloads exactly one SDK release: the one tested end to end with the shim. There is
// no "latest release" lookup, no branch fallback and no directory listing; the plan is the fixed file
// list below and every file must match its size and SHA-256 before it is compiled against or installed.
//
// To move to a newer SDK: test it end to end, then bump kPinnedSdkTag / kPinnedSdkVersion and
// regenerate every entry from a clone of github.com/NVIDIA/DLSS:
//     git show <tag>:<path> | wc -c          (size)
//     git show <tag>:<path> | sha256sum      (SHA-256)
// and check each blob is the real file, not a Git LFS pointer. Only names, sizes and hashes live
// here: no NVIDIA file is ever committed.
inline constexpr std::string_view kPinnedSdkTag     = "v310.9.16";
inline constexpr std::string_view kPinnedSdkVersion = "310.9.16";

struct PinnedSdkFile
{
    std::string_view repoPath; // path inside github.com/NVIDIA/DLSS at kPinnedSdkTag
    uint64_t         size;     // exact byte count
    std::string_view sha256;   // lower-case hex SHA-256
};

// include/: every SDK header (the shim needs the Vulkan ones; the rest keep their includes whole).
inline constexpr std::array<PinnedSdkFile, 23> kPinnedSdkHeaders = {{
    PinnedSdkFile{"include/nvsdk_ngx.h", 40289u, "dc38e7467cf415379c9d12ae1b6e4a494c453ed92720fb53e92aecb523e7b848"},
    PinnedSdkFile{"include/nvsdk_ngx_defs.h", 44313u, "ea23f33497cd274860d1c25a97644fce807dcb0037c594547203343103fad03e"},
    PinnedSdkFile{"include/nvsdk_ngx_defs_dlssd.h", 14693u, "2e97fe1595b1334f71b51724f2cb67496e8c296a7a2eec5606da53055882e716"},
    PinnedSdkFile{"include/nvsdk_ngx_defs_dlssg.h", 23208u, "c29765ab9e0125f9d724ae9811cc2abe03738d17486ec8eee80d78a1504549e1"},
    PinnedSdkFile{"include/nvsdk_ngx_defs_vk.h", 3196u, "0a24d0861ace7d6b9362a67b7f08bea1b33ea123c5ce730b19133de8a891d031"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers.h", 5317u, "5bcbadfe7478b802cf6d3aca4dc5ddd7d0889b99726e69c63f9e9bd555f44471"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_cuda.h", 3593u, "f2851a76107bdf4fbcb7b261f3c35573c312d8ecb4bc18fb02d9e2cec7705042"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_d3d.h", 31976u, "ec75224f36ed6580baaf250fa83620405ad81a1d98c2c436654a0c9cf6a6b8ba"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_dlssd.h", 732u, "a25fdda925b479dfe869593aeba311ef08793da54e0391f2fe2fe756cbef5532"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_dlssd_cuda.h", 29175u, "7e35cde214d905346a487b9a28c05d35e1c55b480e237fe3de69580a7e332730"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_dlssd_d3d.h", 72668u, "6df9d02c6f47feee3afc8d12340a9f554a7ddce4ddacb1b6a13a42b26c2c6293"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_dlssd_vk.h", 38337u, "11df8fbda532a97fe867c8ef2b40058b49b7898183710f3468e55b1eedb8f40b"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_dlssg.h", 732u, "6881d21419c40c78ec948b326902ece09fc112b0223144d51c4905f3fced7a1f"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_dlssg_d3d.h", 17445u, "6335ebcb95de39a361e87fe0257d6ce0723e5d8deaa15db3b35afacf2b3f4220"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_dlssg_vk.h", 17077u, "b371d90b9f4372b9a415e68a0afbdc2f31b7b552e219a9637d848749bc965316"},
    PinnedSdkFile{"include/nvsdk_ngx_helpers_vk.h", 19720u, "c192bff72138f12f770db48e12c1d8f712dfc81ea0e8e055ebb27d8dd1b31623"},
    PinnedSdkFile{"include/nvsdk_ngx_loader.h", 13252u, "abdf5f66a692620538357d29fdf78e3e2a677ee8140b7a638962ecb766585e75"},
    PinnedSdkFile{"include/nvsdk_ngx_params.h", 7744u, "943bc8cc5cdae03b6303016fbad3183636f2335ae27a2d18776798c3b4efabbc"},
    PinnedSdkFile{"include/nvsdk_ngx_params_dlssd.h", 1199u, "d41e3ba8f1d72583b55273092c99bf426dc4a0d46de827229e25d5b1325a370e"},
    PinnedSdkFile{"include/nvsdk_ngx_params_dlssg.h", 6137u, "c24fa5aa68ffa2808c828b75cfa32843f1606f80a145f84055ac450d7e6c74ad"},
    PinnedSdkFile{"include/nvsdk_ngx_standalone_common.h", 12985u, "38413c3338b0aea0202c07da95d426bfee7080a42913823fa2d9dd585b087b53"},
    PinnedSdkFile{"include/nvsdk_ngx_standalone_cuda.h", 10906u, "b23436ed5040051ac8e81554c9af080f2463c941435bbc3b82222e5431a09499"},
    PinnedSdkFile{"include/nvsdk_ngx_vk.h", 38382u, "2d364ce7132881eb669e9498fd570d74cba563b1fbebc82c235f8e1ad2dd8b6d"},
}};

// Linux: the static NGX loader the shim links, and the rel/ runtime libraries installed beside it.
inline constexpr PinnedSdkFile kPinnedLinuxStaticLib =
    PinnedSdkFile{"lib/Linux_x86_64/libnvsdk_ngx.a", 89002u, "d3c50bb0d9624fc35e502a8e929b8fc1e2b505017ebdb84c0d5b627e11a235df"};
inline constexpr std::array<PinnedSdkFile, 3> kPinnedLinuxRuntime = {{
    PinnedSdkFile{"lib/Linux_x86_64/rel/libnvidia-ngx-dlss.so.310.9.16", 59481944u, "30982c937afed85c96b8d313323de9a650a2eec6de1bb0f714b21750f4ce98f6"},
    PinnedSdkFile{"lib/Linux_x86_64/rel/libnvidia-ngx-dlssd.so.310.9.16", 48238232u, "a5d59de18841f15779039dda567a15dd723ba737915f489271fdb5f109fbfb96"},
    PinnedSdkFile{"lib/Linux_x86_64/rel/libnvidia-ngx-dlssg.so.310.9.16", 7391232u, "574839cae01c835de4d5845c36ca9cf75361f8160bd52397142c36a24e29e6f7"},
}};

// Windows: the static NGX loader (dynamic CRT, x64) and the rel/ runtime DLLs.
inline constexpr PinnedSdkFile kPinnedWindowsStaticLib =
    PinnedSdkFile{"lib/Windows_x86_64/x64/nvsdk_ngx_d.lib", 4090658u, "bc43df9ec032004fde681d3e3afd01cde239e03a0125b822e88674c84287f99c"};
inline constexpr std::array<PinnedSdkFile, 3> kPinnedWindowsRuntime = {{
    PinnedSdkFile{"lib/Windows_x86_64/rel/nvngx_dlss.dll", 58956912u, "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"},
    PinnedSdkFile{"lib/Windows_x86_64/rel/nvngx_dlssd.dll", 48343664u, "b49435ae346f227feafe7bbe937d88277ea0ee7323975ec06488f377fdb46cee"},
    PinnedSdkFile{"lib/Windows_x86_64/rel/nvngx_dlssg.dll", 7506544u, "8d59d49b36410dd6b62fef2503a5871d347415bd85d943fa0848563a95dd50c7"},
}};

enum class SdkPlatform
{
    Linux,
    Windows
};

enum class SdkFileKind
{
    Header,
    StaticLib,
    Runtime
};

struct SdkPlanItem
{
    PinnedSdkFile file;
    SdkFileKind   kind;
};

// The fixed download plan for one platform: headers, then the static loader, then the runtimes.
inline std::vector<SdkPlanItem> pinnedSdkPlan(SdkPlatform platform)
{
    const bool isWindows = platform == SdkPlatform::Windows;
    std::vector<SdkPlanItem> plan;
    plan.reserve(kPinnedSdkHeaders.size() + 1 + 3);
    for (const PinnedSdkFile& f : kPinnedSdkHeaders)
    {
        plan.push_back(SdkPlanItem{f, SdkFileKind::Header});
    }
    plan.push_back(SdkPlanItem{isWindows ? kPinnedWindowsStaticLib : kPinnedLinuxStaticLib, SdkFileKind::StaticLib});
    for (const PinnedSdkFile& f : (isWindows ? kPinnedWindowsRuntime : kPinnedLinuxRuntime))
    {
        plan.push_back(SdkPlanItem{f, SdkFileKind::Runtime});
    }
    return plan;
}

// The file name part of a repository path ("lib/Linux_x86_64/libnvsdk_ngx.a" -> "libnvsdk_ngx.a").
inline std::string_view repoBasename(std::string_view repoPath)
{
    const size_t slash = repoPath.rfind('/');
    return slash == std::string_view::npos ? repoPath : repoPath.substr(slash + 1);
}

// True for a 64-character lower-case hex string (the form every pinned SHA-256 is written in).
inline bool isLowerHexSha256(std::string_view hex)
{
    if (hex.size() != 64)
    {
        return false;
    }
    for (char ch : hex)
    {
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f')))
        {
            return false;
        }
    }
    return true;
}

// Verdict on one downloaded SDK file: empty when its size and SHA-256 match the pinned entry, else
// the reason it is refused. actualSha256 is the hex digest of the bytes on disk (either case); an
// empty digest (the file could not be read) is refused too.
inline std::string verifyPinnedSdkFile(const PinnedSdkFile& expected, uint64_t actualSize, std::string_view actualSha256)
{
    const std::string name(repoBasename(expected.repoPath));
    if (actualSize != expected.size)
    {
        return name + " has the wrong size: " + std::to_string(actualSize) + " bytes, expected "
             + std::to_string(expected.size) + ".";
    }
    if (detail::toLowerAscii(actualSha256) != expected.sha256)
    {
        return name + " failed its SHA-256 check: got " + (actualSha256.empty() ? std::string("no digest") : std::string(actualSha256))
             + ", expected " + std::string(expected.sha256) + ".";
    }
    return {};
}

// An installed add-on built against SDK `installedSdkVersion` (the shim's reported sdk_version) is the
// pinned release.
inline bool isPinnedSdkCurrent(std::string_view installedSdkVersion)
{
    return sanitizeSdkVersion(installedSdkVersion) == kPinnedSdkVersion;
}

// A loaded add-on should be offered "Update DLSS...": it predates the shim fixes, or it was built against
// an SDK other than the pinned one.
inline bool shimNeedsUpdate(bool libraryPredatesFixes, std::string_view installedSdkVersion)
{
    return libraryPredatesFixes || !isPinnedSdkCurrent(installedSdkVersion);
}

// Returns a copyable distro-specific compiler install command parsed from /etc/os-release.
inline std::string linuxMissingCompilerHint(std::string_view osReleaseContent)
{
    std::string idLine;
    std::string idLikeLine;
    size_t pos = 0;
    while (pos < osReleaseContent.size())
    {
        size_t eol = osReleaseContent.find('\n', pos);
        if (eol == std::string_view::npos) eol = osReleaseContent.size();
        std::string_view line = osReleaseContent.substr(pos, eol - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.rfind("ID=", 0) == 0)
        {
            idLine = detail::toLowerAscii(line.substr(3));
        }
        else if (line.rfind("ID_LIKE=", 0) == 0)
        {
            idLikeLine = detail::toLowerAscii(line.substr(8));
        }
        pos = eol + 1;
    }

    auto matchesAny = [&](std::initializer_list<std::string_view> names) -> bool {
        for (std::string_view n : names)
        {
            if (detail::tokenListContains(idLine, n) || detail::tokenListContains(idLikeLine, n))
            {
                return true;
            }
        }
        return false;
    };

    if (matchesAny({"arch", "cachyos", "manjaro", "endeavouros", "garuda", "steamos"}))
    {
        return "sudo pacman -S gcc";
    }
    if (matchesAny({"debian", "ubuntu", "linuxmint", "pop", "elementary", "kali", "raspbian"}))
    {
        return "sudo apt install g++";
    }
    if (matchesAny({"fedora", "rhel", "centos", "rocky", "almalinux", "nobara", "bazzite"}))
    {
        return "sudo dnf install gcc-c++";
    }
    if (matchesAny({"opensuse", "opensuse-tumbleweed", "opensuse-leap", "suse", "sles"}))
    {
        return "sudo zypper install gcc-c++";
    }
    return "Install g++ or clang++ using your distribution's package manager";
}

struct LinuxCompileSpec
{
    std::string compiler;       // e.g. "/usr/bin/g++"
    std::string shimIncludeDir; // <shim_src>/include
    std::string sdkIncludeDir;  // <work>/sdk/include
    std::string vkIncludeDir;   // optional <shim_src>/vk_include (empty if using system headers)
    std::string sourceCpp;      // <shim_src>/src/slipstream_ngx.cpp
    std::string ngxStaticLib;   // <work>/sdk/lib/Linux_x86_64/libnvsdk_ngx.a
    std::string exportsMap;     // <shim_src>/src/exports.map
    std::string sdkVersion;     // e.g. "310.9.16"
    std::string outputSo;       // <work>/libslipstream_ngx.so
};

// Pure argv builder for direct execvp() on Linux (zero shell, zero cmake/ninja/vulkan-headers needed).
inline std::vector<std::string> buildLinuxCompileArgs(const LinuxCompileSpec& spec)
{
    const std::string ver = sanitizeSdkVersion(spec.sdkVersion);
    std::vector<std::string> args;
    args.reserve(20);
    args.push_back(spec.compiler.empty() ? std::string("g++") : spec.compiler);
    args.push_back("-std=c++17");
    args.push_back("-O2");
    args.push_back("-shared");
    args.push_back("-fPIC");
    args.push_back("-fvisibility=hidden");
    args.push_back("-fvisibility-inlines-hidden");
    args.push_back("-DSLIP_NR_SDK_VERSION=\"" + ver + "\"");
    args.push_back("-I" + spec.shimIncludeDir);
    args.push_back("-I" + spec.sdkIncludeDir);
    if (!spec.vkIncludeDir.empty())
    {
        args.push_back("-I" + spec.vkIncludeDir);
    }
    args.push_back(spec.sourceCpp);
    args.push_back(spec.ngxStaticLib);
    args.push_back("-ldl");
    args.push_back("-Wl,--version-script=" + spec.exportsMap);
    args.push_back("-Wl,--exclude-libs,ALL");
    args.push_back("-Wl,--no-undefined");
    args.push_back("-o");
    args.push_back(spec.outputSo);
    return args;
}

struct WindowsCompileSpec
{
    std::string vcvarsBat;      // path to VC\Auxiliary\Build\vcvars64.bat
    std::string vsToolset;      // optional e.g. "14.3" for VS 2026 + v143
    std::string shimIncludeDir; // <shim_src>\include
    std::string sdkIncludeDir;  // <work>\sdk\include
    std::string vkIncludeDir;   // optional <shim_src>\vk_include
    std::string sourceCpp;      // <shim_src>\src\slipstream_ngx.cpp
    std::string ngxStaticLib;   // <work>\sdk\lib\Windows_x86_64\x64\nvsdk_ngx_d.lib
    std::string sdkVersion;     // e.g. "310.9.16"
    std::string outputDll;      // <work>\slipstream_ngx.dll
};

// Pure batch-script builder for Windows MSVC cl.exe (zero cmake, zero Vulkan SDK needed).
inline std::string buildWindowsCompileCmd(const WindowsCompileSpec& spec)
{
    const std::string ver = sanitizeSdkVersion(spec.sdkVersion);
    std::string bat;
    bat += "@echo off\r\n";
    bat += "call \"" + spec.vcvarsBat + "\"";
    if (!spec.vsToolset.empty())
    {
        bat += " -vcvars_ver=" + spec.vsToolset;
    }
    bat += "\r\n";
    bat += "if errorlevel 1 exit /b %errorlevel%\r\n";
    bat += "cl.exe /nologo /std:c++17 /O2 /MD /LD /EHsc /DNOMINMAX";
    bat += " /DSLIP_NR_SDK_VERSION=\"\\\"" + ver + "\\\"\"";
    bat += " /I\"" + spec.shimIncludeDir + "\"";
    bat += " /I\"" + spec.sdkIncludeDir + "\"";
    if (!spec.vkIncludeDir.empty())
    {
        bat += " /I\"" + spec.vkIncludeDir + "\"";
    }
    bat += " \"" + spec.sourceCpp + "\"";
    bat += " \"" + spec.ngxStaticLib + "\"";
    bat += " /Fe:\"" + spec.outputDll + "\"";
    bat += " /link /NOIMPLIB advapi32.lib user32.lib shell32.lib ole32.lib\r\n";
    return bat;
}

// Visibility policy for the Preferences "Set up DLSS..." / "Update DLSS..." button.
inline bool shouldShowSetupButton(bool gpuCapable,
                                  bool shimEnabled,
                                  bool shimLoaded,
                                  bool shimAvailable,
                                  bool shimOutdated,
                                  bool& outIsUpdate)
{
    outIsUpdate = false;
    if (!gpuCapable || !shimEnabled)
    {
        return false;
    }
    if (!shimLoaded || !shimAvailable || shimOutdated)
    {
        outIsUpdate = shimLoaded;
        return true;
    }
    return false;
}

} // namespace lldlss

#endif // LL_LLDLSSINSTALLERLOGIC_H
