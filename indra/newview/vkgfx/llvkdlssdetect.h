/**
 * @file llvkdlssdetect.h
 * @brief Pre-shim NVIDIA RTX / DLSS GPU capability detection (pure C++17, no Vulkan/LL headers).
 *
 * Used by VkDeviceContext::pickPhysicalDevice() before any optional DLSS shim is installed,
 * so the viewer knows whether the active GPU can actually run NVIDIA DLSS (Super Resolution,
 * Ray Reconstruction, and advisory Frame Generation hint) without false positives on GTX 16xx
 * (Turing without Tensor Cores), pre-Turing GPUs, Mesa NVK, or non-NVIDIA GPUs.
 */
#ifndef LL_LLVKDLSSDETECT_H
#define LL_LLVKDLSSDETECT_H

#include <cctype>
#include <cstdint>
#include <string_view>

namespace lldlss
{
inline constexpr uint32_t kNvidiaVendorId            = 0x10DEu;
inline constexpr uint32_t kNvidiaProprietaryDriverId = 4u; // VK_DRIVER_ID_NVIDIA_PROPRIETARY

struct GpuDetectInput
{
    uint32_t         vendorId             = 0;
    uint32_t         deviceId             = 0;
    uint32_t         driverId             = 0; // VkDriverId cast to uint32_t
    uint32_t         driverVersion        = 0; // VkPhysicalDeviceProperties::driverVersion
    std::string_view deviceName;               // VkPhysicalDeviceProperties::deviceName
    bool             hasBinaryImport      = false; // VK_NVX_binary_import
    bool             hasImageViewHandle   = false; // VK_NVX_image_view_handle
    bool             hasPipelineFsr       = false; // VK_KHR_fragment_shading_rate + pipelineFragmentShadingRate
    bool             hasCooperativeMatrix = false; // VK_KHR_cooperative_matrix || VK_NV_cooperative_matrix
    bool             hasOpticalFlow       = false; // VK_NV_optical_flow
};

struct GpuDetectResult
{
    bool     dlssCapable    = false;
    uint32_t driverMajor    = 0;
    bool     frameGenLikely = false;
};

namespace detail
{
inline bool containsAsciiCaseInsensitive(std::string_view haystack, std::string_view needle)
{
    if (needle.empty() || haystack.size() < needle.size())
    {
        return false;
    }
    const size_t limit = haystack.size() - needle.size();
    for (size_t i = 0; i <= limit; ++i)
    {
        bool match = true;
        for (size_t j = 0; j < needle.size(); ++j)
        {
            const unsigned char a = static_cast<unsigned char>(haystack[i + j]);
            const unsigned char b = static_cast<unsigned char>(needle[j]);
            if (std::tolower(a) != std::tolower(b))
            {
                match = false;
                break;
            }
        }
        if (match)
        {
            return true;
        }
    }
    return false;
}

inline bool isAdaOrNewerName(std::string_view name)
{
    return containsAsciiCaseInsensitive(name, "RTX 40")
        || containsAsciiCaseInsensitive(name, "RTX 50")
        || containsAsciiCaseInsensitive(name, "RTX 60")
        || containsAsciiCaseInsensitive(name, " Ada")
        || containsAsciiCaseInsensitive(name, "Blackwell");
}

inline bool isAdaOrNewerDeviceId(uint32_t deviceId)
{
    // NVIDIA PCI IDs: Turing 0x1E00..0x21FF, Ampere 0x2200..0x25FF,
    // Ada Lovelace 0x2680..0x28FF, Blackwell 0x2B00..0x2FFF (and future >= 0x2680).
    return deviceId >= 0x2680u;
}
} // namespace detail

inline uint32_t decodeNvidiaDriverMajor(uint32_t vendorId, uint32_t driverId, uint32_t driverVersion)
{
    if (vendorId != kNvidiaVendorId || driverId != kNvidiaProprietaryDriverId)
    {
        return 0u;
    }
    return (driverVersion >> 22) & 0x3ffu;
}

inline GpuDetectResult detectDlssGpu(const GpuDetectInput& in)
{
    GpuDetectResult out{};
    out.driverMajor = decodeNvidiaDriverMajor(in.vendorId, in.driverId, in.driverVersion);

    if (in.vendorId != kNvidiaVendorId || in.driverId != kNvidiaProprietaryDriverId)
    {
        return out;
    }

    // Both NGX binary-import extensions must be exposed by the proprietary driver.
    if (!in.hasBinaryImport || !in.hasImageViewHandle)
    {
        return out;
    }

    // Defensive rejection of GTX GPUs (e.g. Turing GTX 1650/1660 lack Tensor Cores).
    const bool hasGtx = detail::containsAsciiCaseInsensitive(in.deviceName, "GTX");
    if (hasGtx)
    {
        return out;
    }

    // Tensor Core Turing+ gate:
    //   1) Modern driver path: pipelineFragmentShadingRate (Turing+) AND cooperative matrix (Tensor Cores).
    //   2) Older driver fallback (before VK_{KHR,NV}_cooperative_matrix): explicit "RTX" in device name.
    const bool modernTensorGate = in.hasPipelineFsr && in.hasCooperativeMatrix;
    const bool legacyRtxNameFallback = detail::containsAsciiCaseInsensitive(in.deviceName, "RTX");

    out.dlssCapable = modernTensorGate || legacyRtxNameFallback;
    if (!out.dlssCapable)
    {
        return out;
    }

    // Advisory pre-shim Frame Generation hint: requires VK_NV_optical_flow plus Ada (RTX 40)
    // or Blackwell (RTX 50) / newer architecture (Turing & Ampere also expose optical flow
    // but cannot run DLSS Frame Generation).
    if (in.hasOpticalFlow && (detail::isAdaOrNewerDeviceId(in.deviceId) || detail::isAdaOrNewerName(in.deviceName)))
    {
        out.frameGenLikely = true;
    }

    return out;
}

} // namespace lldlss

#endif // LL_LLVKDLSSDETECT_H
