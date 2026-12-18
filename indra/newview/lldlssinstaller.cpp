/**
 * @file lldlssinstaller.cpp
 * @brief Cross-platform in-viewer DLSS Easy Setup installer backend (Option B).
 */
#include "llviewerprecompiledheaders.h"

#include "lldlssinstaller.h"

#include "llapp.h"
#include "llcorehttputil.h"
#include "llcoros.h"
#include "lldir.h"
#include "lleventcoro.h"
#include "llfile.h"
#include "llstring.h"
#include "llviewercontrol.h"
#include "vkgfx/llvkframegenpolicy.h"
#include "vkgfx/llvkneuralrecon.h"
#include "vkgfx/llvulkancontext.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <openssl/sha.h>

#if LL_WINDOWS
#include "llwin32headers.h"
#elif LL_LINUX
#include <cerrno>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace
{
namespace fs = std::filesystem;

std::mutex gAdapterMutex;
std::weak_ptr<LLCoreHttpUtil::HttpCoroutineAdapter> gActiveAdapter;

std::string randomHex8()
{
    std::random_device rd;
    const uint32_t val = rd();
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%08x", static_cast<unsigned>(val));
    return buf;
}

// Lower-case hex SHA-256 of a downloaded file's bytes (OpenSSL, as the rest of the viewer uses).
std::string sha256Hex(const std::string& data)
{
    unsigned char md[SHA256_DIGEST_LENGTH];
    if (!SHA256(reinterpret_cast<const unsigned char*>(data.data()), data.size(), md))
    {
        return {};
    }
    static const char* const kDigits = "0123456789abcdef";
    std::string hex;
    hex.reserve(SHA256_DIGEST_LENGTH * 2);
    for (unsigned char b : md)
    {
        hex.push_back(kDigits[b >> 4]);
        hex.push_back(kDigits[b & 0x0f]);
    }
    return hex;
}

bool fileExists(const fs::path& p)
{
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

bool dirExists(const fs::path& p)
{
    std::error_code ec;
    return fs::is_directory(p, ec);
}

bool readFileTailLines(const fs::path& p, size_t maxLines, std::string& out)
{
    std::ifstream in(p);
    if (!in)
    {
        return false;
    }
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        lines.push_back(std::move(line));
    }
    const size_t start = lines.size() > maxLines ? (lines.size() - maxLines) : 0;
    std::string joined;
    for (size_t i = start; i < lines.size(); ++i)
    {
        if (!joined.empty()) joined.push_back('\n');
        joined += lines[i];
    }
    out = std::move(joined);
    return true;
}

bool readSmallTextFile(const fs::path& p, std::string& out, size_t maxBytes = 16384u)
{
    std::ifstream in(p, std::ios::binary);
    if (!in)
    {
        return false;
    }
    std::string buf(maxBytes, '\0');
    in.read(buf.data(), static_cast<std::streamsize>(maxBytes));
    buf.resize(static_cast<size_t>(in.gcount()));
    out = std::move(buf);
    return true;
}

struct TempDirGuard
{
    fs::path dir;
    ~TempDirGuard()
    {
        if (!dir.empty())
        {
            std::error_code ec;
            fs::remove_all(dir, ec);
        }
    }
};

std::string resolveTargetDir()
{
    const std::string fallback = LLDlssInstaller::defaultInstallDir();
    std::string cfg = gSavedSettings.getString("RenderVKDlssShimPath");
    LLStringUtil::trim(cfg);
    if (cfg.empty())
    {
        return fallback;
    }
#if !LL_WINDOWS
    if (cfg[0] == '~')
    {
        const char* home = std::getenv("HOME");
        if (home && *home)
        {
            cfg = std::string(home) + cfg.substr(1);
        }
    }
#endif
    const fs::path p(cfg);
    if (dirExists(p))
    {
        return p.string();
    }
    // If configured to point directly at the library file, install into its parent directory.
    const std::string ext = p.extension().string();
    if (ext == ".so" || ext == ".dll" || ext == ".SO" || ext == ".DLL")
    {
        const fs::path parent = p.parent_path();
        return parent.empty() ? fallback : parent.string();
    }
    return p.string();
}

bool isValidShimSourceDir(const fs::path& dir)
{
    if (!fileExists(dir / "src" / "slipstream_ngx.cpp")) return false;
    if (!fileExists(dir / "include" / "slipstream_ngx.h")) return false;
#if LL_LINUX
    if (!fileExists(dir / "src" / "exports.map")) return false;
#endif
    return true;
}

bool findShimAndVulkanDirs(std::string& outShimDir, std::string& outVkIncludeDir)
{
    outShimDir.clear();
    outVkIncludeDir.clear();

    std::vector<fs::path> candidates;
    if (gDirUtilp)
    {
        const fs::path roDir(gDirUtilp->getAppRODataDir());
        const fs::path exeDir(gDirUtilp->getExecutableDir());
        if (!roDir.empty())
        {
            candidates.push_back(roDir / "dlss_shim");
        }
        if (!exeDir.empty())
        {
            candidates.push_back(exeDir / "dlss_shim");
            candidates.push_back(exeDir / ".." / "dlss_shim");
            candidates.push_back(exeDir / "dlss_shim_staged");
        }
        // Dev-tree fallback: walk up from executable and RO data dirs looking for contrib/ngxshim.
        for (const fs::path& base : {exeDir, roDir})
        {
            fs::path cur = base;
            for (int depth = 0; depth < 5 && !cur.empty(); ++depth)
            {
                candidates.push_back(cur / "contrib" / "ngxshim");
                const fs::path parent = cur.parent_path();
                if (parent == cur) break;
                cur = parent;
            }
        }
    }

    fs::path chosen;
    for (const fs::path& c : candidates)
    {
        if (isValidShimSourceDir(c))
        {
            std::error_code ec;
            const fs::path canon = fs::weakly_canonical(c, ec);
            chosen = ec ? c : canon;
            break;
        }
    }
    if (chosen.empty())
    {
        return false;
    }

    outShimDir = chosen.string();

    // Locate Khronos Vulkan C headers:
    //   1) Staged beside shim source (<dlss_shim>/vk_include/vulkan/vulkan.h)
    //   2) Dev-tree vendored headers (<repo>/indra/newview/vkgfx/third_party/vulkan/include)
    //   3) Windows %VULKAN_SDK%\Include fallback
    const fs::path stagedVk = chosen / "vk_include";
    if (fileExists(stagedVk / "vulkan" / "vulkan.h"))
    {
        outVkIncludeDir = stagedVk.string();
        return true;
    }

    const fs::path devRepoVk = chosen / ".." / ".." / "indra" / "newview" / "vkgfx" / "third_party" / "vulkan" / "include";
    if (fileExists(devRepoVk / "vulkan" / "vulkan.h"))
    {
        std::error_code ec;
        const fs::path canon = fs::weakly_canonical(devRepoVk, ec);
        outVkIncludeDir = (ec ? devRepoVk : canon).string();
        return true;
    }

#if LL_WINDOWS
    if (const char* vkSdk = std::getenv("VULKAN_SDK"); vkSdk && *vkSdk)
    {
        const fs::path sdkInc = fs::path(vkSdk) / "Include";
        if (fileExists(sdkInc / "vulkan" / "vulkan.h"))
        {
            outVkIncludeDir = sdkInc.string();
            return true;
        }
    }
    return false;
#else
    // On Linux, empty vkIncludeDir is acceptable if system /usr/include/vulkan/vulkan.h exists.
    return fileExists("/usr/include/vulkan/vulkan.h") || fileExists("/usr/local/include/vulkan/vulkan.h");
#endif
}

#if LL_LINUX
std::string findLinuxCompiler()
{
    const char* names[] = {"g++", "clang++", "c++"};
    const char* pathEnv = std::getenv("PATH");
    std::vector<std::string> dirs;
    if (pathEnv && *pathEnv)
    {
        std::string_view sv(pathEnv);
        size_t pos = 0;
        while (pos <= sv.size())
        {
            const size_t colon = sv.find(':', pos);
            const std::string_view seg = (colon == std::string_view::npos) ? sv.substr(pos) : sv.substr(pos, colon - pos);
            if (!seg.empty())
            {
                dirs.emplace_back(seg);
            }
            if (colon == std::string_view::npos) break;
            pos = colon + 1;
        }
    }
    dirs.emplace_back("/usr/bin");
    dirs.emplace_back("/usr/local/bin");

    for (const char* bin : names)
    {
        for (const std::string& d : dirs)
        {
            const std::string candidate = d + "/" + bin;
            if (::access(candidate.c_str(), X_OK) == 0)
            {
                return candidate;
            }
        }
    }
    return {};
}
#endif

#if LL_WINDOWS
std::wstring utf8ToWide(const std::string& s)
{
    if (s.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring w(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), needed);
    return w;
}

std::string runProcessCaptureStdoutWin(const std::wstring& cmdLine, DWORD timeoutMs)
{
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readPipe = nullptr;
    HANDLE writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0))
    {
        return {};
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmdLine;
    const BOOL ok = CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(writePipe);
    if (!ok)
    {
        CloseHandle(readPipe);
        return {};
    }

    const DWORD waitRes = WaitForSingleObject(pi.hProcess, timeoutMs);
    if (waitRes == WAIT_TIMEOUT)
    {
        TerminateProcess(pi.hProcess, 1);
    }

    std::string out;
    char buf[512];
    DWORD avail = 0;
    while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0)
    {
        DWORD bytesRead = 0;
        if (!ReadFile(readPipe, buf, sizeof(buf), &bytesRead, nullptr) || bytesRead == 0)
        {
            break;
        }
        out.append(buf, bytesRead);
    }

    CloseHandle(readPipe);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    while (!out.empty() && (out.back() == '\r' || out.back() == '\n' || out.back() == ' '))
    {
        out.pop_back();
    }
    return out;
}

bool findWindowsCompiler(std::string& outVcvarsBat, std::string& outToolset)
{
    outVcvarsBat.clear();
    outToolset.clear();

    std::vector<fs::path> vswherePaths;
    if (const char* pf86 = std::getenv("ProgramFiles(x86)"); pf86 && *pf86)
    {
        vswherePaths.push_back(fs::path(pf86) / "Microsoft Visual Studio" / "Installer" / "vswhere.exe");
    }
    vswherePaths.push_back(fs::path("C:\\Program Files (x86)\\Microsoft Visual Studio\\Installer\\vswhere.exe"));

    fs::path vswhere;
    for (const fs::path& p : vswherePaths)
    {
        if (fileExists(p))
        {
            vswhere = p;
            break;
        }
    }

    if (!vswhere.empty())
    {
        const std::wstring wExe = L"\"" + vswhere.wstring() + L"\"";
        const std::string installPath = runProcessCaptureStdoutWin(
            wExe + L" -latest -version [17.0,19.0) -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath",
            5000);
        if (!installPath.empty())
        {
            const fs::path vcvars = fs::path(installPath) / "VC" / "Auxiliary" / "Build" / "vcvars64.bat";
            if (fileExists(vcvars))
            {
                outVcvarsBat = vcvars.string();
                const std::string verStr = runProcessCaptureStdoutWin(
                    wExe + L" -latest -version [17.0,19.0) -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion",
                    5000);
                unsigned major = 0;
                if (std::sscanf(verStr.c_str(), "%u", &major) == 1 && major >= 18u)
                {
                    const std::string v143Path = runProcessCaptureStdoutWin(
                        wExe + L" -latest -version [18.0,19.0) -products * -requires Microsoft.VisualStudio.Component.VC.v143.x86.x64 -property installationPath",
                        5000);
                    if (!v143Path.empty())
                    {
                        outToolset = "14.3";
                    }
                }
                return true;
            }
        }
    }

    // Fallback probe of standard VS 2022 / 2026 installation directories.
    const char* roots[] = {"C:\\Program Files\\Microsoft Visual Studio", "C:\\Program Files (x86)\\Microsoft Visual Studio"};
    const char* years[] = {"2022", "18", "2026"};
    const char* editions[] = {"BuildTools", "Community", "Professional", "Enterprise"};
    for (const char* root : roots)
    {
        for (const char* year : years)
        {
            for (const char* ed : editions)
            {
                const fs::path vcvars = fs::path(root) / year / ed / "VC" / "Auxiliary" / "Build" / "vcvars64.bat";
                if (fileExists(vcvars))
                {
                    outVcvarsBat = vcvars.string();
                    return true;
                }
            }
        }
    }
    return false;
}
#endif

// Performs one HTTP GET inside the installer coroutine; supports immediate cancellation via cancel().
bool httpGetBytes(const std::string& url,
                  unsigned int timeoutSec,
                  std::string& outBody,
                  S32& outCode,
                  std::string& outErr)
{
    outBody.clear();
    outCode = 0;
    outErr.clear();

    LLCore::HttpRequest::policy_t policy(LLCore::HttpRequest::DEFAULT_POLICY_ID);
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t adapter(
        new LLCoreHttpUtil::HttpCoroutineAdapter("DLSSInstaller", policy));
    LLCore::HttpRequest::ptr_t request(new LLCore::HttpRequest);
    LLCore::HttpOptions::ptr_t options(new LLCore::HttpOptions);
    options->setTimeout(timeoutSec);
    options->setTransferTimeout(timeoutSec * 2u);
    options->setRetries(1);
    options->setFollowRedirects(true);

    LLCore::HttpHeaders::ptr_t headers(new LLCore::HttpHeaders);
    headers->append("User-Agent", "SlipstreamViewer");

    struct AdapterLease
    {
        explicit AdapterLease(const LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t& a)
        {
            std::lock_guard<std::mutex> lock(gAdapterMutex);
            gActiveAdapter = a;
        }
        ~AdapterLease()
        {
            std::lock_guard<std::mutex> lock(gAdapterMutex);
            gActiveAdapter.reset();
        }
    } lease(adapter);

    LLSD result = adapter->getRawAndSuspend(request, url, options, headers);
    const LLSD& http = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
    const LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(http);
    outCode = status.isHttpStatus() ? static_cast<S32>(status.getType()) : 0;
    if (!status || (status.isHttpStatus() && (outCode < 200 || outCode >= 300)))
    {
        const std::string detail = status.toString();
        if (status.isHttpStatus())
        {
            outErr = "HTTP " + std::to_string(outCode) + (detail.empty() ? "" : (" (" + detail + ")"));
        }
        else
        {
            outErr = detail.empty() ? status.toTerseString() : (status.toTerseString() + " (" + detail + ")");
        }
        return false;
    }

    const LLSD::Binary& raw = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW].asBinary();
    outBody.assign(reinterpret_cast<const char*>(raw.data()), raw.size());
    return true;
}

bool writeBinaryFile(const fs::path& dest, const std::string& data, std::string& outErr)
{
    std::error_code ec;
    fs::create_directories(dest.parent_path(), ec);
    std::ofstream out(dest, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        outErr = "Could not open file for writing: " + dest.string();
        return false;
    }
    if (!data.empty())
    {
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
    }
    if (!out.flush())
    {
        outErr = "Write failed (disk full?): " + dest.string();
        return false;
    }
    return true;
}

bool installFileAtomic(const fs::path& src, const fs::path& targetDir, const std::string& destName, std::string& outErr)
{
    const fs::path destPath = targetDir / destName;
    const fs::path tmpPath = targetDir / ("." + destName + "." + randomHex8() + ".tmp");

    std::error_code ec;
    fs::copy_file(src, tmpPath, fs::copy_options::overwrite_existing, ec);
    if (ec)
    {
        outErr = "Failed to copy " + destName + " into " + targetDir.string() + ": " + ec.message();
        fs::remove(tmpPath, ec);
        return false;
    }

#if LL_LINUX
    ::chmod(tmpPath.c_str(), 0755);
#endif

    if (LLFile::replace(tmpPath.string(), destPath.string()) != 0)
    {
        fs::remove(tmpPath, ec);
#if LL_WINDOWS
        outErr = "Failed to install " + destName + " into " + targetDir.string()
               + " (a currently loaded DLL may be locked; close other Slipstream instances and try again).";
#else
        outErr = "Failed to replace " + destPath.string();
#endif
        return false;
    }
    return true;
}

} // namespace

LLDlssInstaller& LLDlssInstaller::instance()
{
    static LLDlssInstaller s;
    return s;
}

std::string LLDlssInstaller::licenseUrl()
{
    return "https://github.com/NVIDIA/DLSS/blob/" + std::string(lldlss::kPinnedSdkTag) + "/LICENSE.txt";
}

std::string LLDlssInstaller::wikiUrl()
{
    return "https://slipstreamviewer.org/wiki/dlss-rr/";
}

std::string LLDlssInstaller::defaultInstallDir()
{
    if (!gDirUtilp)
    {
        return {};
    }
    return gDirUtilp->add(gDirUtilp->getOSUserAppDir(), "dlss");
}

bool LLDlssInstaller::shouldOfferButton(bool& outIsUpdate)
{
    const bool gpuCapable = LLVulkanContext::instance().dlssGpuCapable();
    const bool shimEnabled = gSavedSettings.getU32("RenderVKDlssShim") != 0;
    const LLVKNeuralRecon& nr = LLVKNeuralRecon::instance();
    const bool shimLoaded = nr.loaded();
    const bool shimAvailable = nr.available();
    // Outdated: the shim predates its fixes, or it was built against an SDK other than the pinned one.
    const bool shimOutdated = shimLoaded
        && lldlss::shimNeedsUpdate(llfg::addonPredatesFixes(nr.libraryVersion().c_str()), nr.sdkVersion());
    return lldlss::shouldShowSetupButton(gpuCapable, shimEnabled, shimLoaded, shimAvailable, shimOutdated, outIsUpdate);
}

LLDlssInstaller::PrereqReport LLDlssInstaller::checkPrerequisites() const
{
    PrereqReport report{};
    report.targetDir = resolveTargetDir();

#if (!defined(__x86_64__) && !defined(_M_X64)) || LL_DARWIN
    report.status = PrereqStatus::UnsupportedArch;
    report.missingSummary = "NVIDIA DLSS is only supported on 64-bit x86 (x86_64) Linux and Windows systems.";
    return report;
#else

#if LL_LINUX
    if (fileExists("/.flatpak-info") || std::getenv("FLATPAK_ID") != nullptr)
    {
        report.status = PrereqStatus::FlatpakSandbox;
        report.missingSummary = "Slipstream is running inside a Flatpak sandbox without a C++ compiler. "
                                "Build the DLSS add-on from a host terminal instead.";
        report.installCommand = "git clone --depth 1 --branch " + std::string(lldlss::kPinnedSdkTag)
                              + " https://github.com/NVIDIA/DLSS && ./contrib/ngxshim/build.sh --flatpak ./DLSS";
        return report;
    }
#endif

    if (!findShimAndVulkanDirs(report.shimSourceDir, report.vkIncludeDir))
    {
        report.status = PrereqStatus::MissingShimSource;
        report.missingSummary = "Bundled DLSS shim sources or Khronos Vulkan headers were not found in this installation.";
        return report;
    }

#if LL_LINUX
    report.compilerPath = findLinuxCompiler();
    if (report.compilerPath.empty())
    {
        std::string osRelease;
        readSmallTextFile("/etc/os-release", osRelease);
        report.status = PrereqStatus::MissingCompiler;
        report.missingSummary = "A C++ compiler (g++ or clang++) is required to build the local DLSS add-on.";
        report.installCommand = lldlss::linuxMissingCompilerHint(osRelease);
        return report;
    }
#elif LL_WINDOWS
    if (!findWindowsCompiler(report.compilerPath, report.vsToolset))
    {
        report.status = PrereqStatus::MissingCompiler;
        report.missingSummary = "Visual Studio Build Tools (C++ x64 workload) are required to build the local DLSS add-on.";
        report.installCommand = "winget install Microsoft.VisualStudio.2022.BuildTools "
                                "--override \"--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended\"";
        return report;
    }
#endif

    report.status = PrereqStatus::Ready;
    return report;
#endif
}

bool LLDlssInstaller::startInstall()
{
    bool expected = false;
    if (!mRunning.compare_exchange_strong(expected, true))
    {
        return false;
    }
    mCancelRequested.store(false);
    setState(Phase::CheckingPrereqs, 0.02f, "Checking local build prerequisites...");

    const std::string coroName = LLCoros::instance().launch("DLSSInstaller", [this]() {
        runInstallCoro();
    });
    if (coroName.empty())
    {
        mRunning.store(false);
        setState(Phase::Failed, 0.0f, "Could not start DLSS installer task.");
        return false;
    }
    return true;
}

void LLDlssInstaller::cancel()
{
    mCancelRequested.store(true);
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t active;
    {
        std::lock_guard<std::mutex> lock(gAdapterMutex);
        active = gActiveAdapter.lock();
    }
    if (active)
    {
        active->cancelSuspendedOperation();
    }
}

void LLDlssInstaller::reset()
{
    if (mRunning.load())
    {
        return;
    }
    std::lock_guard<std::mutex> lock(mMutex);
    mSnapshot = Snapshot{};
}

LLDlssInstaller::Snapshot LLDlssInstaller::snapshot() const
{
    std::lock_guard<std::mutex> lock(mMutex);
    return mSnapshot;
}

void LLDlssInstaller::setState(Phase phase,
                               float progress,
                               const std::string& statusText,
                               const std::string& detailText,
                               const std::string& installedVersion)
{
    std::lock_guard<std::mutex> lock(mMutex);
    mSnapshot.phase = phase;
    mSnapshot.progress = std::clamp(progress, 0.0f, 1.0f);
    mSnapshot.statusText = statusText;
    mSnapshot.detailText = detailText;
    if (!installedVersion.empty() || phase == Phase::Idle)
    {
        mSnapshot.installedVersion = installedVersion;
    }
}

bool LLDlssInstaller::isCancelled() const
{
    return mCancelRequested.load() || LLApp::isExiting();
}

void LLDlssInstaller::runInstallCoro()
{
    struct RunningGuard
    {
        std::atomic<bool>& flag;
        ~RunningGuard() { flag.store(false); }
    } runningGuard{mRunning};

    auto failWith = [&](const std::string& msg, const std::string& detail = std::string()) {
        LL_WARNS("DLSSInstaller") << msg << (detail.empty() ? "" : (" | " + detail)) << LL_ENDL;
        setState(Phase::Failed, 0.0f, msg, detail);
    };

    auto cancelOut = [&]() {
        LL_INFOS("DLSSInstaller") << "DLSS installation cancelled." << LL_ENDL;
        setState(Phase::Cancelled, 0.0f, "DLSS setup was cancelled.");
    };

    // 1. Re-check prerequisites.
    setState(Phase::CheckingPrereqs, 0.02f, "Checking local build prerequisites...");
    const PrereqReport prereq = checkPrerequisites();
    if (isCancelled()) { cancelOut(); return; }
    if (prereq.status != PrereqStatus::Ready)
    {
        failWith(prereq.missingSummary, prereq.installCommand);
        return;
    }

    // 2. Create RAII temp workspace.
    TempDirGuard workGuard;
    {
        const fs::path tempBase = gDirUtilp ? fs::path(gDirUtilp->getTempDir()) : fs::temp_directory_path();
        workGuard.dir = tempBase / ("slipstream-dlss-setup-" + randomHex8());
        std::error_code ec;
        if (!fs::create_directories(workGuard.dir, ec))
        {
            failWith("Could not create temporary build folder: " + workGuard.dir.string(), ec.message());
            return;
        }
    }

    // 3. The fixed download plan of the pinned SDK release (no release query, no listing).
    const std::string ref(lldlss::kPinnedSdkTag);
    const std::string sdkVersion(lldlss::kPinnedSdkVersion);
#if LL_WINDOWS
    const lldlss::SdkPlatform platform = lldlss::SdkPlatform::Windows;
#else
    const lldlss::SdkPlatform platform = lldlss::SdkPlatform::Linux;
#endif
    const std::vector<lldlss::SdkPlanItem> plan = lldlss::pinnedSdkPlan(platform);
    const fs::path sdkDir = workGuard.dir / "sdk";

    fs::path staticLibLocalPath;
    std::vector<std::string> runtimeFileNames;
    for (const lldlss::SdkPlanItem& item : plan)
    {
        if (item.kind == lldlss::SdkFileKind::StaticLib)
        {
            staticLibLocalPath = sdkDir / fs::path(std::string(item.file.repoPath));
        }
        else if (item.kind == lldlss::SdkFileKind::Runtime)
        {
            runtimeFileNames.emplace_back(lldlss::repoBasename(item.file.repoPath));
        }
    }
    LL_INFOS("DLSSInstaller") << "Downloading pinned NVIDIA DLSS SDK " << ref << " (" << plan.size() << " files)" << LL_ENDL;

    // 4. Download every file into the work folder: raw.githubusercontent.com first (regular Git blobs,
    //    as NVIDIA/DLSS v310.9.16 ships), media.githubusercontent.com when a binary comes back as a Git
    //    LFS pointer (or raw fails). Whichever was fetched must match its pinned size and SHA-256 before
    //    anything is compiled or installed; one mismatch fails the setup with nothing installed.
    const size_t totalItems = plan.size();
    const size_t totalHeaders = lldlss::kPinnedSdkHeaders.size();
    const size_t totalRuntime = runtimeFileNames.size();
    size_t runtimeIdx = 0;
    for (size_t i = 0; i < totalItems; ++i)
    {
        if (isCancelled()) { cancelOut(); return; }
        const lldlss::SdkPlanItem& item = plan[i];
        const std::string repoPath(item.file.repoPath);
        const std::string fileName(lldlss::repoBasename(item.file.repoPath));
        const fs::path destPath = sdkDir / fs::path(repoPath);
        const bool isBinary = item.kind != lldlss::SdkFileKind::Header;
        const float frac = 0.05f + 0.67f * (static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, totalItems)));

        std::string status;
        switch (item.kind)
        {
        case lldlss::SdkFileKind::Header:
            status = "Downloading NVIDIA DLSS SDK " + sdkVersion + " headers (" + std::to_string(i + 1) + "/"
                   + std::to_string(totalHeaders) + ")...";
            break;
        case lldlss::SdkFileKind::StaticLib:
            status = "Downloading NVIDIA NGX loader library...";
            break;
        case lldlss::SdkFileKind::Runtime:
            ++runtimeIdx;
            status = "Downloading NVIDIA DLSS runtime (" + std::to_string(runtimeIdx) + "/"
                   + std::to_string(totalRuntime) + "): " + fileName;
            break;
        }
        setState(Phase::Downloading, frac, status);

        const std::string rawUrl = lldlss::githubRawUrl(ref, repoPath);
        if (rawUrl.empty())
        {
            failWith("Invalid NVIDIA DLSS SDK path in the pinned file list: " + repoPath + ".");
            return;
        }

        std::string bytes;
        S32 code = 0;
        std::string err;
        const unsigned int timeout = isBinary ? 180u : 45u;
        bool ok = httpGetBytes(rawUrl, timeout, bytes, code, err);
        if (isCancelled()) { cancelOut(); return; }

        if (isBinary)
        {
            const bool needLfsFallback = !ok || lldlss::isLfsPointer(std::string_view(bytes.data(), std::min<size_t>(bytes.size(), 256u)));
            if (needLfsFallback)
            {
                const std::string mediaUrl = lldlss::githubMediaUrl(ref, repoPath);
                if (!mediaUrl.empty())
                {
                    std::string mediaBytes;
                    S32 mediaCode = 0;
                    std::string mediaErr;
                    if (httpGetBytes(mediaUrl, timeout, mediaBytes, mediaCode, mediaErr))
                    {
                        bytes = std::move(mediaBytes);
                        ok = true;
                        err.clear();
                    }
                    else if (!ok)
                    {
                        err += " | LFS fallback: " + mediaErr;
                    }
                }
                if (isCancelled()) { cancelOut(); return; }
            }
        }

        if (!ok)
        {
            failWith("Failed to download " + fileName + " from GitHub.", err);
            return;
        }

        if (isBinary && lldlss::isLfsPointer(std::string_view(bytes.data(), std::min<size_t>(bytes.size(), 256u))))
        {
            failWith("Download returned a Git LFS pointer instead of binary data for " + fileName + ".",
                     "GitHub LFS media download may be rate-limited or unavailable.");
            return;
        }

        // Verify before the bytes reach the work folder: only a file matching the tested release is
        // ever compiled against or installed.
        const std::string verdict = lldlss::verifyPinnedSdkFile(item.file, static_cast<uint64_t>(bytes.size()), sha256Hex(bytes));
        if (!verdict.empty())
        {
            failWith("The downloaded NVIDIA DLSS SDK " + sdkVersion + " file " + fileName
                         + " does not match the tested release. Nothing was installed.",
                     verdict);
            return;
        }

        std::string writeErr;
        if (!writeBinaryFile(destPath, bytes, writeErr))
        {
            failWith("Could not save downloaded file " + fileName + ".", writeErr);
            return;
        }
    }

    if (isCancelled()) { cancelOut(); return; }

    // 5. Compile the MIT shim off the main thread so the UI never blocks.
    setState(Phase::Compiling, 0.76f, "Compiling Slipstream DLSS add-on locally...");

    const fs::path buildLogPath = workGuard.dir / "build.log";
    const fs::path shimDir(prereq.shimSourceDir);
#if LL_LINUX
    const fs::path builtShimPath = workGuard.dir / "libslipstream_ngx.so";
    lldlss::LinuxCompileSpec compileSpec{};
    compileSpec.compiler       = prereq.compilerPath;
    compileSpec.shimIncludeDir = (shimDir / "include").string();
    compileSpec.sdkIncludeDir  = (sdkDir / "include").string();
    compileSpec.vkIncludeDir   = prereq.vkIncludeDir;
    compileSpec.sourceCpp      = (shimDir / "src" / "slipstream_ngx.cpp").string();
    compileSpec.ngxStaticLib   = staticLibLocalPath.string();
    compileSpec.exportsMap     = (shimDir / "src" / "exports.map").string();
    compileSpec.sdkVersion     = sdkVersion;
    compileSpec.outputSo       = builtShimPath.string();
    const std::vector<std::string> compileArgs = lldlss::buildLinuxCompileArgs(compileSpec);
#elif LL_WINDOWS
    const fs::path builtShimPath = workGuard.dir / "slipstream_ngx.dll";
    const fs::path buildBatPath  = workGuard.dir / "build.bat";
    lldlss::WindowsCompileSpec compileSpec{};
    compileSpec.vcvarsBat      = prereq.compilerPath;
    compileSpec.vsToolset      = prereq.vsToolset;
    compileSpec.shimIncludeDir = (shimDir / "include").string();
    compileSpec.sdkIncludeDir  = (sdkDir / "include").string();
    compileSpec.vkIncludeDir   = prereq.vkIncludeDir;
    compileSpec.sourceCpp      = (shimDir / "src" / "slipstream_ngx.cpp").string();
    compileSpec.ngxStaticLib   = staticLibLocalPath.string();
    compileSpec.sdkVersion     = sdkVersion;
    compileSpec.outputDll      = builtShimPath.string();
    {
        std::string batErr;
        if (!writeBinaryFile(buildBatPath, lldlss::buildWindowsCompileCmd(compileSpec), batErr))
        {
            failWith("Could not write temporary build script.", batErr);
            return;
        }
    }
#endif

    std::atomic<bool> compileDone{false};
    bool compileOk = false;
    bool compileWasCancelled = false;
    std::string compileErr;

    std::thread compilerThread([&]() {
#if LL_LINUX
        // Prepare execvp argv before fork() so the child calls only async-signal-safe functions.
        std::vector<char*> argv;
        argv.reserve(compileArgs.size() + 1);
        for (const std::string& a : compileArgs)
        {
            argv.push_back(const_cast<char*>(a.c_str()));
        }
        argv.push_back(nullptr);

        const std::string logStr = buildLogPath.string();
        const pid_t pid = ::fork();
        if (pid < 0)
        {
            compileErr = "fork() failed: " + std::string(std::strerror(errno));
            compileDone.store(true);
            return;
        }
        if (pid == 0)
        {
            const int nullFd = ::open("/dev/null", O_RDONLY);
            if (nullFd >= 0)
            {
                ::dup2(nullFd, STDIN_FILENO);
                if (nullFd > STDERR_FILENO) ::close(nullFd);
            }
            const int logFd = ::open(logStr.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (logFd >= 0)
            {
                ::dup2(logFd, STDOUT_FILENO);
                ::dup2(logFd, STDERR_FILENO);
                if (logFd > STDERR_FILENO) ::close(logFd);
            }
            ::execvp(argv[0], argv.data());
            ::_exit(127);
        }

        int status = 0;
        while (true)
        {
            const pid_t r = ::waitpid(pid, &status, WNOHANG);
            if (r == pid)
            {
                if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
                {
                    compileOk = true;
                }
                else
                {
                    compileErr = "Compiler exited with code "
                               + std::to_string(WIFEXITED(status) ? WEXITSTATUS(status) : -1);
                }
                break;
            }
            if (r < 0)
            {
                if (errno == EINTR) continue;
                compileErr = "waitpid() failed: " + std::string(std::strerror(errno));
                break;
            }
            if (isCancelled())
            {
                compileWasCancelled = true;
                ::kill(pid, SIGTERM);
                bool reaped = false;
                for (int k = 0; k < 40; ++k)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                    if (::waitpid(pid, &status, WNOHANG) == pid)
                    {
                        reaped = true;
                        break;
                    }
                }
                if (!reaped)
                {
                    ::kill(pid, SIGKILL);
                    ::waitpid(pid, &status, 0);
                }
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
#elif LL_WINDOWS
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;

        const std::wstring wLog = utf8ToWide(buildLogPath.string());
        HANDLE logHandle = CreateFileW(wLog.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa,
                                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (logHandle == INVALID_HANDLE_VALUE)
        {
            compileErr = "Could not create build log file.";
            compileDone.store(true);
            return;
        }

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = logHandle;
        si.hStdError  = logHandle;
        si.hStdInput  = GetStdHandle(STD_INPUT_HANDLE);

        PROCESS_INFORMATION pi{};
        // Extra outer quotes required by cmd.exe /c so paths containing spaces are preserved.
        std::wstring cmd = L"cmd.exe /c \"\"" + utf8ToWide(buildBatPath.string()) + L"\"\"";
        const std::wstring wWork = utf8ToWide(workGuard.dir.string());
        const BOOL started = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                                            CREATE_NO_WINDOW, nullptr, wWork.c_str(), &si, &pi);
        CloseHandle(logHandle);
        if (!started)
        {
            compileErr = "Failed to launch MSVC compiler (CreateProcessW error "
                       + std::to_string(GetLastError()) + ").";
            compileDone.store(true);
            return;
        }

        while (true)
        {
            const DWORD w = WaitForSingleObject(pi.hProcess, 50);
            if (w == WAIT_OBJECT_0)
            {
                DWORD exitCode = 1;
                GetExitCodeProcess(pi.hProcess, &exitCode);
                if (exitCode == 0)
                {
                    compileOk = true;
                }
                else
                {
                    compileErr = "MSVC compiler exited with code " + std::to_string(exitCode);
                }
                break;
            }
            if (w != WAIT_TIMEOUT)
            {
                compileErr = "WaitForSingleObject failed during compile.";
                break;
            }
            if (isCancelled())
            {
                compileWasCancelled = true;
                TerminateProcess(pi.hProcess, 1);
                WaitForSingleObject(pi.hProcess, 2000);
                break;
            }
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
#endif
        compileDone.store(true);
    });

    while (!compileDone.load())
    {
        llcoro::suspendUntilTimeout(0.05f);
    }
    compilerThread.join();

    if (compileWasCancelled || isCancelled())
    {
        cancelOut();
        return;
    }

    if (!compileOk || !fileExists(builtShimPath))
    {
        std::string logTail;
        readFileTailLines(buildLogPath, 20, logTail);
        failWith("Local compilation of the DLSS add-on failed.",
                 logTail.empty() ? compileErr : (compileErr + "\n" + logTail));
        return;
    }

    // 6. Atomic install into targetDir.
    setState(Phase::Installing, 0.92f, "Installing DLSS add-on and NVIDIA runtime libraries...");
    const fs::path targetDir(prereq.targetDir);
    {
        std::error_code ec;
        fs::create_directories(targetDir, ec);
        if (!dirExists(targetDir))
        {
            failWith("Could not create DLSS install folder: " + targetDir.string(), ec.message());
            return;
        }
    }

    std::vector<fs::path> installedPaths;
    {
        std::string instErr;
#if LL_LINUX
        const std::string shimFileName = "libslipstream_ngx.so";
        const fs::path relSrcDir = sdkDir / "lib" / "Linux_x86_64" / "rel";
#elif LL_WINDOWS
        const std::string shimFileName = "slipstream_ngx.dll";
        const fs::path relSrcDir = sdkDir / "lib" / "Windows_x86_64" / "rel";
#endif
        if (!installFileAtomic(builtShimPath, targetDir, shimFileName, instErr))
        {
            failWith("Failed to install " + shimFileName + ".", instErr);
            return;
        }
        installedPaths.push_back(targetDir / shimFileName);

        for (const std::string& rtName : runtimeFileNames)
        {
            if (isCancelled()) { cancelOut(); return; }
            if (!installFileAtomic(relSrcDir / rtName, targetDir, rtName, instErr))
            {
                failWith("Failed to install " + rtName + ".", instErr);
                return;
            }
            installedPaths.push_back(targetDir / rtName);
        }
    }

#if LL_LINUX
    // Remove stale versioned NVIDIA runtime .so.* files from previous installs.
    {
        const std::set<std::string> keep(runtimeFileNames.begin(), runtimeFileNames.end());
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(targetDir, ec))
        {
            if (!entry.is_regular_file(ec)) continue;
            const std::string fname = entry.path().filename().string();
            const bool isDlssRt = fname.rfind("libnvidia-ngx-dlss.so.", 0) == 0
                               || fname.rfind("libnvidia-ngx-dlssd.so.", 0) == 0
                               || fname.rfind("libnvidia-ngx-dlssg.so.", 0) == 0;
            if (isDlssRt && keep.find(fname) == keep.end())
            {
                std::error_code rmEc;
                fs::remove(entry.path(), rmEc);
                LL_INFOS("DLSSInstaller") << "Removed stale DLSS runtime library: " << fname << LL_ENDL;
            }
        }
    }
#endif

    // Verify every installed file exists and is non-empty.
    for (const fs::path& p : installedPaths)
    {
        std::error_code ec;
        const uintmax_t sz = fs::file_size(p, ec);
        if (ec || sz == 0)
        {
            failWith("Installed file verification failed for " + p.filename().string() + ".");
            return;
        }
    }

    LL_INFOS("DLSSInstaller") << "Successfully installed DLSS add-on (SDK " << sdkVersion
                              << ") into " << targetDir.string() << LL_ENDL;
    setState(Phase::Done,
             1.0f,
             "DLSS add-on installed (SDK " + sdkVersion + "). Restart Slipstream to enable DLSS.",
             targetDir.string(),
             sdkVersion);
}
