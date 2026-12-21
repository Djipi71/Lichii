// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <cstdlib>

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
    LogDownloads = 1u << 8,        ///< Log the images TextureCache::DownloadMemory downloads
};

/// The image whose upload (TextureCache::RefreshContents) runs on this thread, if any.
inline thread_local const void* t_uploading = nullptr;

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
