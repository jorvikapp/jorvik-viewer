/**
 * @file lldlssinstaller.h
 * @brief Cross-platform in-viewer DLSS Easy Setup installer backend (Option B).
 *
 * Downloads the pinned NVIDIA DLSS SDK release (lldlss::kPinnedSdkTag, a fixed file list with
 * sizes and SHA-256 checked before use) directly from https://github.com/NVIDIA/DLSS onto the
 * user's machine (only after explicit user consent in the UI), compiles Slipstream's
 * MIT-licensed shim (dlss_shim/ / contrib/ngxshim/) locally against the downloaded SDK
 * and bundled Apache-2.0 Khronos Vulkan headers, and atomically installs the shim plus
 * runtime libraries into the user's dlss/ directory.
 */
#ifndef LL_LLDLSSINSTALLER_H
#define LL_LLDLSSINSTALLER_H

#include "lldlssinstallerlogic.h"

#include <atomic>
#include <mutex>
#include <string>

class LLDlssInstaller
{
public:
    using Phase        = lldlss::Phase;
    using PrereqStatus = lldlss::PrereqStatus;

    struct PrereqReport
    {
        PrereqStatus status = PrereqStatus::Ready;
        std::string  compilerPath;   // e.g. "/usr/bin/g++" or VS install path
        std::string  vsToolset;      // e.g. "14.3" on Windows if VS 2026 + v143
        std::string  shimSourceDir;  // resolved <app_dir>/dlss_shim or dev contrib/ngxshim
        std::string  vkIncludeDir;   // resolved bundled Khronos vk_include (empty if system)
        std::string  targetDir;      // resolved user dlss/ dir (respecting RenderVKDlssShimPath if set to a dir, else getOSUserAppDir()/dlss)
        std::string  missingSummary; // short user-friendly explanation
        std::string  installCommand; // copyable distro / winget / flatpak host command when missing
    };

    struct Snapshot
    {
        Phase       phase    = Phase::Idle;
        float       progress = 0.0f; // 0..1
        std::string statusText;      // e.g. "Downloading NVIDIA DLSS runtime (2/3)..."
        std::string detailText;      // extra info / last lines of compiler error on failure
        std::string installedVersion;// e.g. "310.9.16" on Done

        bool active() const { return lldlss::isPhaseActive(phase); }
    };

    static LLDlssInstaller& instance();

    PrereqReport checkPrerequisites() const;
    bool         startInstall();
    void         cancel();
    void         reset();
    Snapshot     snapshot() const;

    static std::string licenseUrl();
    static std::string wikiUrl();
    static std::string defaultInstallDir();
    static bool        shouldOfferButton(bool& outIsUpdate);

private:
    LLDlssInstaller() = default;

    void runInstallCoro();
    void setState(Phase phase,
                  float progress,
                  const std::string& statusText,
                  const std::string& detailText = std::string(),
                  const std::string& installedVersion = std::string());
    bool isCancelled() const;

    mutable std::mutex mMutex;
    Snapshot           mSnapshot;
    std::atomic<bool>  mCancelRequested{false};
    std::atomic<bool>  mRunning{false};
};

#endif // LL_LLDLSSINSTALLER_H
