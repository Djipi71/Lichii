// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <atomic>
#include <cstdlib>
#include <string>
#include <string_view>

#include "common/common_types.h"

// Debug: performance switches flipped at run time (debug server tool perf_switch, or
// EDEN_NX2_PERF=<bits> at start), to measure what each GPU path costs in one session.
// Most of them give wrong output on purpose: they measure, they do not fix.
namespace VideoCommon::Nx2Perf {

enum Bit : u32 {
    SkipTextureDownload = 1u << 0, ///< TextureCache::DownloadMemory downloads nothing
    SkipClear = 1u << 1,           ///< RasterizerVulkan::Clear clears nothing
    SkipCpuReadFlush = 1u << 2,    ///< Guest CPU reads of GPU-written memory do not wait
    SkipDraw = 1u << 3,            ///< RasterizerVulkan::Draw/DrawIndirect draw nothing
    SkipCompute = 1u << 4,         ///< RasterizerVulkan::DispatchCompute dispatches nothing
    SkipUploadFlush = 1u << 5,     ///< Image uploads do not download overlapping GPU images
    SkipDmaFlush = 1u << 6,        ///< DMA engine reads do not download GPU images
    LogDownloads = 1u << 8,
    LogCopies = 1u << 9,
    NoGpuDmaCopy = 1u << 7,        ///< Same-shape DMA image copies stay on the CPU           ///< Log DMA launches and 2D blits with their host time        ///< Log the images TextureCache::DownloadMemory downloads
};

/// The image whose upload (TextureCache::RefreshContents) runs on this thread, if any.
inline thread_local const void* t_uploading = nullptr;

/// Debug: where the flushes that reach TextureCache::DownloadMemory come from. Each thread keeps
/// the outermost sites (file, line) that were entered; lends to GPURender carry them over.
struct SiteStack {
    std::array<const char*, 4> files{};
    std::array<u32, 4> lines{};
    u32 depth{};
    bool dma{}; ///< Inside MaxwellDMA::Launch
};
inline thread_local SiteStack t_sites;

struct Site {
    explicit Site(const char* file, u32 line) noexcept {
        if (t_sites.depth < t_sites.files.size()) {
            t_sites.files[t_sites.depth] = file;
            t_sites.lines[t_sites.depth] = line;
        }
        ++t_sites.depth;
    }
    ~Site() {
        --t_sites.depth;
    }
    Site(const Site&) = delete;
    Site& operator=(const Site&) = delete;
};

/// Runs "call" with "sites" as this thread's site stack (a lend to another thread).
template <typename Call>
void WithSites(const SiteStack& sites, Call&& call) {
    const SiteStack saved = t_sites;
    t_sites = sites;
    call();
    t_sites = saved;
}

inline std::string SitesText() {
    std::string text;
    const u32 count = t_sites.depth < 4 ? t_sites.depth : 4;
    for (u32 i = 0; i < count; ++i) {
        const char* file = t_sites.files[i] ? t_sites.files[i] : "?";
        const char* slash = file;
        const bool path = std::string_view{file}.ends_with(".cpp") ||
                          std::string_view{file}.ends_with(".h");
        for (const char* c = file; path && *c; ++c) {
            if (*c == '/' || *c == '\\') {
                slash = c + 1;
            }
        }
        text += slash;
        text += ':';
        text += std::to_string(t_sites.lines[i]);
        text += i + 1 < count ? " > " : "";
    }
    return text.empty() ? std::string{"none"} : text;
}

/// Debug: the last line where the accelerated DMA image copy gave up (0: it did not).
inline std::atomic<u32> g_dma_reject{};
#define NX2_DMA_REJECT(value)                                                                      \
    (::VideoCommon::Nx2Perf::g_dma_reject.store(__LINE__, std::memory_order_relaxed), value)

struct DmaScope {
    DmaScope() noexcept : previous{t_sites.dma} {
        t_sites.dma = true;
        g_dma_reject.store(0, std::memory_order_relaxed);
    }
    ~DmaScope() {
        t_sites.dma = previous;
    }
    bool previous;
};

#define NX2_PERF_SITE(name) const ::VideoCommon::Nx2Perf::Site nx2_perf_site_{name, __LINE__}

inline std::atomic<u32>& Bits() {
    static std::atomic<u32> bits{[] {
        const char* env = std::getenv("EDEN_NX2_PERF");
        return env ? static_cast<u32>(std::strtoul(env, nullptr, 0)) : 0u;
    }()};
    return bits;
}

[[nodiscard]] inline bool On(Bit bit) {
    return (Bits().load(std::memory_order_relaxed) & bit) != 0;
}

} // namespace VideoCommon::Nx2Perf
