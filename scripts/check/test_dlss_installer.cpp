// Host C++ unit tests for pre-shim RTX GPU detection and DLSS Easy Setup installer logic
// (indra/newview/vkgfx/llvkdlssdetect.h and indra/newview/lldlssinstallerlogic.h).
#include "lldlssinstallerlogic.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace
{
int gFailures = 0;

void check(bool cond, const char* expr, int line)
{
    if (!cond)
    {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
        ++gFailures;
    }
}

#define CHECK(x) check(static_cast<bool>(x), #x, __LINE__)

uint32_t encodeNvidiaVer(uint32_t major, uint32_t minor = 0, uint32_t patch = 0)
{
    return ((major & 0x3ffu) << 22) | ((minor & 0xffu) << 14) | ((patch & 0xffu) << 6);
}

bool containsArg(const std::vector<std::string>& args, const std::string& needle)
{
    return std::find(args.begin(), args.end(), needle) != args.end();
}

void testGpuDetection()
{
    using namespace lldlss;

    // RTX 2080 (Turing) -> DLSS capable, FG not likely
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x1E82u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(550, 78);
        in.deviceName = "NVIDIA GeForce RTX 2080";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        in.hasOpticalFlow = true;
        const auto r = detectDlssGpu(in);
        CHECK(r.dlssCapable);
        CHECK(r.driverMajor == 550u);
        CHECK(!r.frameGenLikely);
    }

    // RTX 3090 (Ampere) -> DLSS capable, FG not likely (even with VK_NV_optical_flow)
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x2204u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(560, 94);
        in.deviceName = "NVIDIA GeForce RTX 3090";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        in.hasOpticalFlow = true;
        const auto r = detectDlssGpu(in);
        CHECK(r.dlssCapable);
        CHECK(r.driverMajor == 560u);
        CHECK(!r.frameGenLikely);
    }

    // RTX 4090 (Ada) -> DLSS capable + FG likely
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x2684u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(572, 16);
        in.deviceName = "NVIDIA GeForce RTX 4090";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        in.hasOpticalFlow = true;
        const auto r = detectDlssGpu(in);
        CHECK(r.dlssCapable);
        CHECK(r.driverMajor == 572u);
        CHECK(r.frameGenLikely);
    }

    // RTX 5090 (Blackwell) -> DLSS capable + FG likely
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x2B85u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(576, 2);
        in.deviceName = "NVIDIA GeForce RTX 5090";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        in.hasOpticalFlow = true;
        const auto r = detectDlssGpu(in);
        CHECK(r.dlssCapable);
        CHECK(r.driverMajor == 576u);
        CHECK(r.frameGenLikely);
    }

    // RTX 4070 with zero deviceId (name fallback for Ada FG) + optical flow
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(565);
        in.deviceName = "NVIDIA GeForce RTX 4070 SUPER";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        in.hasOpticalFlow = true;
        const auto r = detectDlssGpu(in);
        CHECK(r.dlssCapable);
        CHECK(r.frameGenLikely);
    }

    // RTX 4090 without VK_NV_optical_flow -> DLSS capable, FG NOT likely
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x2684u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(570);
        in.deviceName = "NVIDIA GeForce RTX 4090";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        in.hasOpticalFlow = false;
        const auto r = detectDlssGpu(in);
        CHECK(r.dlssCapable);
        CHECK(!r.frameGenLikely);
    }

    // Older driver fallback (no cooperative matrix exposed yet) with "RTX" in name
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x1F02u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(525);
        in.deviceName = "NVIDIA GeForce RTX 2070";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = false;
        const auto r = detectDlssGpu(in);
        CHECK(r.dlssCapable);
        CHECK(r.driverMajor == 525u);
    }

    // GTX 1660 (Turing with FSR, no Tensor Cores / no cooperative matrix) -> REJECTED
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x2184u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(560);
        in.deviceName = "NVIDIA GeForce GTX 1660";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = false;
        const auto r = detectDlssGpu(in);
        CHECK(!r.dlssCapable);
        CHECK(!r.frameGenLikely);
    }

    // Defensive GTX rejection even if cooperative matrix were somehow set
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x2182u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(560);
        in.deviceName = "NVIDIA GeForce GTX 1660 Ti";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        const auto r = detectDlssGpu(in);
        CHECK(!r.dlssCapable);
    }

    // Missing NGX extension (VK_NVX_binary_import) -> REJECTED
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x2684u;
        in.driverId = kNvidiaProprietaryDriverId;
        in.driverVersion = encodeNvidiaVer(572);
        in.deviceName = "NVIDIA GeForce RTX 4090";
        in.hasBinaryImport = false;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        const auto r = detectDlssGpu(in);
        CHECK(!r.dlssCapable);
    }

    // Mesa NVK (open-source driverId = 25) -> REJECTED
    {
        GpuDetectInput in{};
        in.vendorId = kNvidiaVendorId;
        in.deviceId = 0x2684u;
        in.driverId = 25u; // VK_DRIVER_ID_MESA_NVK
        in.driverVersion = encodeNvidiaVer(24, 3);
        in.deviceName = "NVIDIA GeForce RTX 4090 (NVK)";
        in.hasBinaryImport = true;
        in.hasImageViewHandle = true;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        in.hasOpticalFlow = true;
        const auto r = detectDlssGpu(in);
        CHECK(!r.dlssCapable);
        CHECK(r.driverMajor == 0u);
        CHECK(!r.frameGenLikely);
    }

    // AMD RDNA3 -> REJECTED
    {
        GpuDetectInput in{};
        in.vendorId = 0x1002u;
        in.deviceId = 0x744Cu;
        in.driverId = 3u; // RADV
        in.driverVersion = encodeNvidiaVer(24);
        in.deviceName = "AMD Radeon RX 7900 XTX";
        in.hasBinaryImport = false;
        in.hasImageViewHandle = false;
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        const auto r = detectDlssGpu(in);
        CHECK(!r.dlssCapable);
        CHECK(r.driverMajor == 0u);
        CHECK(!r.frameGenLikely);
    }

    // Intel Arc -> REJECTED
    {
        GpuDetectInput in{};
        in.vendorId = 0x8086u;
        in.deviceId = 0x56A0u;
        in.driverId = 6u; // ANV
        in.driverVersion = encodeNvidiaVer(24);
        in.deviceName = "Intel(R) Arc(tm) A770 Graphics";
        in.hasPipelineFsr = true;
        in.hasCooperativeMatrix = true;
        const auto r = detectDlssGpu(in);
        CHECK(!r.dlssCapable);
        CHECK(r.driverMajor == 0u);
    }
}

void testSetupButtonTruthTable()
{
    using namespace lldlss;
    bool isUpdate = true;

    // RTX + enabled + not loaded -> Setup
    CHECK(shouldShowSetupButton(true, true, false, false, false, isUpdate));
    CHECK(!isUpdate);

    // RTX + enabled + loaded + available + outdated -> Update
    CHECK(shouldShowSetupButton(true, true, true, true, true, isUpdate));
    CHECK(isUpdate);

    // RTX + enabled + loaded + unavailable (e.g. missing runtime DLL) -> Update
    CHECK(shouldShowSetupButton(true, true, true, false, false, isUpdate));
    CHECK(isUpdate);

    // RTX + enabled + loaded + available + up-to-date -> hidden
    CHECK(!shouldShowSetupButton(true, true, true, true, false, isUpdate));
    CHECK(!isUpdate);

    // RTX + RenderVKDlssShim=0 -> hidden
    CHECK(!shouldShowSetupButton(true, false, false, false, false, isUpdate));
    CHECK(!shouldShowSetupButton(true, false, true, false, true, isUpdate));

    // Non-RTX -> hidden regardless of shim state
    CHECK(!shouldShowSetupButton(false, true, false, false, false, isUpdate));
    CHECK(!shouldShowSetupButton(false, true, true, false, true, isUpdate));
}

void testLfsPointerDetection()
{
    using namespace lldlss;

    const std::string pointer =
        "version https://git-lfs.github.com/spec/v1\n"
        "oid sha256:4d7a214614ab2935c943f9e0ff69d22eadbb8f32b1258daaa5e2ca24d17e2393\n"
        "size 48123456\n";
    CHECK(isLfsPointer(pointer));

    const std::string bomPointer = std::string("\xEF\xBB\xBF") + pointer;
    CHECK(isLfsPointer(bomPointer));

    const std::string elf("\x7f""ELF\x02\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00", 16);
    CHECK(!isLfsPointer(elf));

    const std::string pe("MZ\x90\x00\x03\x00\x00\x00\x04\x00\x00\x00", 12);
    CHECK(!isLfsPointer(pe));

    CHECK(!isLfsPointer(""));
    CHECK(!isLfsPointer("version https://git-lfs.github.com/spec/"));
}

void testUrlsAndPathValidation()
{
    using namespace lldlss;

    CHECK(githubRawUrl("v310.9.16", "include/nvsdk_ngx_vk.h")
          == "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx_vk.h");
    CHECK(githubMediaUrl("main", "lib/Linux_x86_64/libnvsdk_ngx.a")
          == "https://media.githubusercontent.com/media/NVIDIA/DLSS/main/lib/Linux_x86_64/libnvsdk_ngx.a");

    // Path traversal & bad characters rejected
    CHECK(githubRawUrl("main", "../etc/passwd").empty());
    CHECK(githubRawUrl("main", "include/../nvsdk_ngx_vk.h").empty());
    CHECK(githubMediaUrl("main", "/abs/path.so").empty());
    CHECK(githubMediaUrl("main", "lib/evil.so?token=1").empty());
    CHECK(githubMediaUrl("../evil", "lib/Linux_x86_64/libnvsdk_ngx.a").empty());
    CHECK(githubRawUrl("v310.9.16", "include//sub").empty());
    CHECK(!isSafeBasename("../evil.so"));
    CHECK(!isSafeBasename("a/b.h"));
    CHECK(!isSafeBasename("a\\b.h"));
    CHECK(isSafeBasename("libnvidia-ngx-dlss.so.310.9.16"));
}

bool planHasBasename(const std::vector<lldlss::SdkPlanItem>& plan, std::string_view name, lldlss::SdkFileKind kind)
{
    for (const auto& item : plan)
    {
        if (lldlss::repoBasename(item.file.repoPath) == name && item.kind == kind)
        {
            return true;
        }
    }
    return false;
}

size_t countKind(const std::vector<lldlss::SdkPlanItem>& plan, lldlss::SdkFileKind kind)
{
    return static_cast<size_t>(std::count_if(plan.begin(), plan.end(),
                                             [kind](const lldlss::SdkPlanItem& i) { return i.kind == kind; }));
}

void testPinnedSdkPlan()
{
    using namespace lldlss;

    CHECK(kPinnedSdkTag == "v310.9.16");
    CHECK(kPinnedSdkVersion == "310.9.16");
    CHECK(sanitizeSdkVersion(kPinnedSdkTag) == kPinnedSdkVersion);
    CHECK(isSafeRepoRef(kPinnedSdkTag));

    const auto linuxPlan = pinnedSdkPlan(SdkPlatform::Linux);
    const auto winPlan = pinnedSdkPlan(SdkPlatform::Windows);

    // Linux: 23 headers, the static loader, the three rel/ runtimes of the pinned version.
    CHECK(linuxPlan.size() == 27u);
    CHECK(countKind(linuxPlan, SdkFileKind::Header) == 23u);
    CHECK(countKind(linuxPlan, SdkFileKind::StaticLib) == 1u);
    CHECK(countKind(linuxPlan, SdkFileKind::Runtime) == 3u);
    CHECK(planHasBasename(linuxPlan, "nvsdk_ngx_vk.h", SdkFileKind::Header));
    CHECK(planHasBasename(linuxPlan, "nvsdk_ngx_helpers_dlssd_vk.h", SdkFileKind::Header));
    CHECK(planHasBasename(linuxPlan, "libnvsdk_ngx.a", SdkFileKind::StaticLib));
    CHECK(planHasBasename(linuxPlan, "libnvidia-ngx-dlss.so.310.9.16", SdkFileKind::Runtime));
    CHECK(planHasBasename(linuxPlan, "libnvidia-ngx-dlssd.so.310.9.16", SdkFileKind::Runtime));
    CHECK(planHasBasename(linuxPlan, "libnvidia-ngx-dlssg.so.310.9.16", SdkFileKind::Runtime));
    for (const auto& item : linuxPlan)
    {
        CHECK(item.file.repoPath.find("Windows") == std::string_view::npos);
        if (item.kind == SdkFileKind::Runtime)
        {
            CHECK(item.file.repoPath.rfind("lib/Linux_x86_64/rel/", 0) == 0);
            // The runtime libraries carry the pinned version in their names.
            const std::string_view name = repoBasename(item.file.repoPath);
            CHECK(name.size() > kPinnedSdkVersion.size()
                  && name.substr(name.size() - kPinnedSdkVersion.size()) == kPinnedSdkVersion);
        }
    }

    // Windows: the same headers, the x64 dynamic-CRT loader, the three rel/ DLLs.
    CHECK(winPlan.size() == 27u);
    CHECK(countKind(winPlan, SdkFileKind::Header) == 23u);
    CHECK(planHasBasename(winPlan, "nvsdk_ngx_d.lib", SdkFileKind::StaticLib));
    CHECK(planHasBasename(winPlan, "nvngx_dlss.dll", SdkFileKind::Runtime));
    CHECK(planHasBasename(winPlan, "nvngx_dlssd.dll", SdkFileKind::Runtime));
    CHECK(planHasBasename(winPlan, "nvngx_dlssg.dll", SdkFileKind::Runtime));
    CHECK(countKind(winPlan, SdkFileKind::Runtime) == 3u);
    for (const auto& item : winPlan)
    {
        CHECK(item.file.repoPath.find("Linux") == std::string_view::npos);
        CHECK(item.file.repoPath.find("/dev/") == std::string_view::npos);
    }
    CHECK(kPinnedWindowsStaticLib.repoPath == "lib/Windows_x86_64/x64/nvsdk_ngx_d.lib");

    // Every entry: safe path, real size, 64-char lower-case hex digest, unique, pinned-tag URLs.
    for (const auto* plan : {&linuxPlan, &winPlan})
    {
        std::vector<std::string_view> seen;
        for (const auto& item : *plan)
        {
            CHECK(isSafeRepoPath(item.file.repoPath));
            CHECK(item.file.size > 0u);
            CHECK(isLowerHexSha256(item.file.sha256));
            CHECK(std::find(seen.begin(), seen.end(), item.file.repoPath) == seen.end());
            seen.push_back(item.file.repoPath);
            const std::string raw = githubRawUrl(kPinnedSdkTag, item.file.repoPath);
            CHECK(raw.find("/NVIDIA/DLSS/v310.9.16/") != std::string::npos);
            CHECK(raw.find("/main/") == std::string::npos);
            CHECK(githubMediaUrl(kPinnedSdkTag, item.file.repoPath).find("/NVIDIA/DLSS/v310.9.16/") != std::string::npos);
            if (item.kind != SdkFileKind::Header)
            {
                // Real binaries, not LFS pointer text (pointers are ~130 bytes).
                CHECK(item.file.size > 4096u);
            }
        }
    }
    CHECK(!isLowerHexSha256("DC38E7467CF415379C9D12AE1B6E4A494C453ED92720FB53E92AECB523E7B848"));
    CHECK(!isLowerHexSha256("dc38e7"));
}

void testPinnedSdkVerification()
{
    using namespace lldlss;

    const PinnedSdkFile& hdr = kPinnedSdkHeaders[0];
    CHECK(hdr.repoPath == "include/nvsdk_ngx.h");

    // Exact size + digest: accepted (digest case does not matter).
    CHECK(verifyPinnedSdkFile(hdr, hdr.size, hdr.sha256).empty());
    CHECK(verifyPinnedSdkFile(hdr, hdr.size, detail::toLowerAscii(hdr.sha256)).empty());
    {
        std::string upper(hdr.sha256);
        for (char& ch : upper) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        CHECK(verifyPinnedSdkFile(hdr, hdr.size, upper).empty());
    }

    // Hash mismatch (one nibble flipped): refused, naming the file.
    {
        std::string bad(hdr.sha256);
        bad[0] = bad[0] == '0' ? '1' : '0';
        const std::string why = verifyPinnedSdkFile(hdr, hdr.size, bad);
        CHECK(!why.empty());
        CHECK(why.find("nvsdk_ngx.h") != std::string::npos);
        CHECK(why.find("SHA-256") != std::string::npos);
    }

    // Size mismatch: refused even with the right digest.
    {
        const std::string why = verifyPinnedSdkFile(hdr, hdr.size + 1u, hdr.sha256);
        CHECK(!why.empty());
        CHECK(why.find("size") != std::string::npos);
    }

    // An LFS pointer served in place of a runtime library: wrong size and digest, refused.
    {
        const PinnedSdkFile& rt = kPinnedLinuxRuntime[0];
        const std::string why = verifyPinnedSdkFile(rt, 133u,
            "4d7a214614ab2935c943f9e0ff69d22eadbb8f32b1258daaa5e2ca24d17e2393");
        CHECK(!why.empty());
    }

    // Unreadable / empty digest, or a truncated one: refused.
    CHECK(!verifyPinnedSdkFile(hdr, hdr.size, "").empty());
    CHECK(!verifyPinnedSdkFile(hdr, hdr.size, hdr.sha256.substr(0, 63)).empty());
    CHECK(!verifyPinnedSdkFile(kPinnedWindowsStaticLib, kPinnedWindowsStaticLib.size, kPinnedLinuxStaticLib.sha256).empty());
}

void testPinnedSdkCurrent()
{
    using namespace lldlss;

    // An install of the pinned release is current: the shim reports the SDK version it was built with.
    CHECK(isPinnedSdkCurrent("310.9.16"));
    CHECK(isPinnedSdkCurrent("v310.9.16"));
    CHECK(!isPinnedSdkCurrent("310.9.1"));
    CHECK(!isPinnedSdkCurrent("310.10.0"));
    CHECK(!isPinnedSdkCurrent("main"));
    CHECK(!isPinnedSdkCurrent("unknown"));
    CHECK(!isPinnedSdkCurrent(""));

    CHECK(!shimNeedsUpdate(false, "310.9.16"));
    CHECK(shimNeedsUpdate(true, "310.9.16"));   // shim predates fixes
    CHECK(shimNeedsUpdate(false, "310.5.3"));   // other SDK
    CHECK(shimNeedsUpdate(false, ""));

    // Button: a loaded, available pinned install hides it; another SDK shows "Update".
    bool isUpdate = true;
    CHECK(!shouldShowSetupButton(true, true, true, true, shimNeedsUpdate(false, "310.9.16"), isUpdate));
    CHECK(!isUpdate);
    CHECK(shouldShowSetupButton(true, true, true, true, shimNeedsUpdate(false, "310.5.3"), isUpdate));
    CHECK(isUpdate);
}

void testDistroCompilerHints()
{
    using namespace lldlss;

    CHECK(linuxMissingCompilerHint("NAME=\"Arch Linux\"\nID=arch\n") == "sudo pacman -S gcc");
    CHECK(linuxMissingCompilerHint("NAME=\"CachyOS\"\nID=cachyos\nID_LIKE=arch\n") == "sudo pacman -S gcc");
    CHECK(linuxMissingCompilerHint("ID=manjaro\nID_LIKE=arch\n") == "sudo pacman -S gcc");
    CHECK(linuxMissingCompilerHint("NAME=\"Ubuntu\"\nID=ubuntu\nID_LIKE=debian\n") == "sudo apt install g++");
    CHECK(linuxMissingCompilerHint("ID=\"linuxmint\"\nID_LIKE=\"ubuntu debian\"\n") == "sudo apt install g++");
    CHECK(linuxMissingCompilerHint("NAME=\"Fedora Linux\"\nID=fedora\n") == "sudo dnf install gcc-c++");
    CHECK(linuxMissingCompilerHint("ID=\"rhel\"\nID_LIKE=\"fedora\"\n") == "sudo dnf install gcc-c++");
    CHECK(linuxMissingCompilerHint("ID=\"opensuse-tumbleweed\"\nID_LIKE=\"opensuse suse\"\n") == "sudo zypper install gcc-c++");
    CHECK(linuxMissingCompilerHint("ID=nixos\n").find("g++") != std::string::npos);
    CHECK(linuxMissingCompilerHint("").find("g++") != std::string::npos);
}

void testCompileBuilders()
{
    using namespace lldlss;

    // Linux compile args
    {
        LinuxCompileSpec spec{};
        spec.compiler = "/usr/bin/g++";
        spec.shimIncludeDir = "/opt/slipstream/dlss_shim/include";
        spec.sdkIncludeDir = "/tmp/work/sdk/include";
        spec.vkIncludeDir = "/opt/slipstream/dlss_shim/vk_include";
        spec.sourceCpp = "/opt/slipstream/dlss_shim/src/slipstream_ngx.cpp";
        spec.ngxStaticLib = "/tmp/work/sdk/lib/Linux_x86_64/libnvsdk_ngx.a";
        spec.exportsMap = "/opt/slipstream/dlss_shim/src/exports.map";
        spec.sdkVersion = "v310.9.16";
        spec.outputSo = "/tmp/work/libslipstream_ngx.so";

        const auto args = buildLinuxCompileArgs(spec);
        CHECK(args.front() == "/usr/bin/g++");
        CHECK(containsArg(args, "-std=c++17"));
        CHECK(containsArg(args, "-O2"));
        CHECK(containsArg(args, "-shared"));
        CHECK(containsArg(args, "-fPIC"));
        CHECK(containsArg(args, "-fvisibility=hidden"));
        CHECK(containsArg(args, "-fvisibility-inlines-hidden"));
        CHECK(containsArg(args, "-DSLIP_NR_SDK_VERSION=\"310.9.16\""));
        CHECK(containsArg(args, "-I/opt/slipstream/dlss_shim/include"));
        CHECK(containsArg(args, "-I/tmp/work/sdk/include"));
        CHECK(containsArg(args, "-I/opt/slipstream/dlss_shim/vk_include"));
        CHECK(containsArg(args, "/opt/slipstream/dlss_shim/src/slipstream_ngx.cpp"));
        CHECK(containsArg(args, "/tmp/work/sdk/lib/Linux_x86_64/libnvsdk_ngx.a"));
        CHECK(containsArg(args, "-ldl"));
        CHECK(containsArg(args, "-Wl,--version-script=/opt/slipstream/dlss_shim/src/exports.map"));
        CHECK(containsArg(args, "-Wl,--exclude-libs,ALL"));
        CHECK(containsArg(args, "-Wl,--no-undefined"));
        CHECK(args.size() >= 2 && args[args.size() - 2] == "-o" && args.back() == "/tmp/work/libslipstream_ngx.so");
    }

    // Linux version injection sanitization & empty vkIncludeDir
    {
        LinuxCompileSpec spec{};
        spec.compiler = "/usr/bin/clang++";
        spec.shimIncludeDir = "/shim/include";
        spec.sdkIncludeDir = "/sdk/include";
        spec.sourceCpp = "/shim/src/slipstream_ngx.cpp";
        spec.ngxStaticLib = "/sdk/libnvsdk_ngx.a";
        spec.exportsMap = "/shim/src/exports.map";
        spec.sdkVersion = "310;rm -rf /";
        spec.outputSo = "/out/libslipstream_ngx.so";

        const auto args = buildLinuxCompileArgs(spec);
        CHECK(containsArg(args, "-DSLIP_NR_SDK_VERSION=\"unknown\""));
        CHECK(!containsArg(args, "-I"));
    }

    // Windows compile script with VS 2026 + v143 toolset
    {
        WindowsCompileSpec spec{};
        spec.vcvarsBat = "C:\\Program Files\\Microsoft Visual Studio\\18\\Community\\VC\\Auxiliary\\Build\\vcvars64.bat";
        spec.vsToolset = "14.3";
        spec.shimIncludeDir = "C:\\Slipstream\\dlss_shim\\include";
        spec.sdkIncludeDir = "C:\\Temp\\sdk\\include";
        spec.vkIncludeDir = "C:\\Slipstream\\dlss_shim\\vk_include";
        spec.sourceCpp = "C:\\Slipstream\\dlss_shim\\src\\slipstream_ngx.cpp";
        spec.ngxStaticLib = "C:\\Temp\\sdk\\lib\\Windows_x86_64\\nvsdk_ngx_d.lib";
        spec.sdkVersion = "310.9.16";
        spec.outputDll = "C:\\Temp\\slipstream_ngx.dll";

        const std::string bat = buildWindowsCompileCmd(spec);
        CHECK(bat.find("vcvars64.bat\" -vcvars_ver=14.3") != std::string::npos);
        CHECK(bat.find("cl.exe /nologo /std:c++17 /O2 /MD /LD /EHsc /DNOMINMAX") != std::string::npos);
        CHECK(bat.find("/DSLIP_NR_SDK_VERSION=\"\\\"310.9.16\\\"\"") != std::string::npos);
        CHECK(bat.find("/I\"C:\\Slipstream\\dlss_shim\\vk_include\"") != std::string::npos);
        CHECK(bat.find("/Fe:\"C:\\Temp\\slipstream_ngx.dll\"") != std::string::npos);
        CHECK(bat.find("/link /NOIMPLIB") != std::string::npos);
    }

    // Windows compile script without vsToolset (VS 2022 default)
    {
        WindowsCompileSpec spec{};
        spec.vcvarsBat = "C:\\Program Files\\Microsoft Visual Studio\\2022\\BuildTools\\VC\\Auxiliary\\Build\\vcvars64.bat";
        spec.shimIncludeDir = "C:\\Slipstream\\dlss_shim\\include";
        spec.sdkIncludeDir = "C:\\Temp\\sdk\\include";
        spec.sourceCpp = "C:\\Slipstream\\dlss_shim\\src\\slipstream_ngx.cpp";
        spec.ngxStaticLib = "C:\\Temp\\sdk\\lib\\Windows_x86_64\\nvsdk_ngx_d.lib";
        spec.sdkVersion = "310.9.16";
        spec.outputDll = "C:\\Temp\\slipstream_ngx.dll";

        const std::string bat = buildWindowsCompileCmd(spec);
        CHECK(bat.find("-vcvars_ver=") == std::string::npos);
        CHECK(bat.find("vcvars64.bat\"\r\n") != std::string::npos);
    }
}

void testStagedMitShimManifest()
{
    using namespace lldlss;

    CHECK(kStagedMitShimFiles.size() == 8u);
    for (std::string_view f : kStagedMitShimFiles)
    {
        CHECK(f.find("nvsdk") == std::string_view::npos);
        CHECK(f.find("nvngx") == std::string_view::npos);
        CHECK(f.find("nvidia") == std::string_view::npos);
        CHECK(f.find(".dll") == std::string_view::npos);
        CHECK(f.find(".so") == std::string_view::npos);
        CHECK(f.find(".lib") == std::string_view::npos);
        CHECK(f.find(".a") == std::string_view::npos);
    }
}
} // namespace

int main()
{
    testGpuDetection();
    testSetupButtonTruthTable();
    testLfsPointerDetection();
    testUrlsAndPathValidation();
    testPinnedSdkPlan();
    testPinnedSdkVerification();
    testPinnedSdkCurrent();
    testDistroCompilerHints();
    testCompileBuilders();
    testStagedMitShimManifest();

    if (gFailures != 0)
    {
        std::fprintf(stderr, "%d test(s) FAILED\n", gFailures);
        return 1;
    }
    return 0;
}
