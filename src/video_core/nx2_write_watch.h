// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Debug: EDEN_NX2_WRITE_WATCH=<low hex>:<high hex> logs the first write each writer makes to each
// 1 MiB page of that GPU range (or of device memory, for buffer cache writes), and the images the
// texture cache creates there, so what fills (or never fills) a texture can be found.

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string_view>
#include <utility>

#include "common/common_types.h"
#include "common/logging.h"

namespace VideoCommon::WriteWatch {

struct Range {
    u64 low{};
    u64 high{};
};

inline const Range& WatchedRange() {
    static const Range range = [] {
        Range result;
        const char* value = std::getenv("EDEN_NX2_WRITE_WATCH");
        if (value == nullptr) {
            return result;
        }
        char* end{};
        result.low = std::strtoull(value, &end, 16);
        result.high = (end != nullptr && *end == ':') ? std::strtoull(end + 1, nullptr, 16) : 0;
        return result;
    }();
    return range;
}

inline bool Enabled() {
    return WatchedRange().high != 0;
}

/// Logs the first write of writer to each 1 MiB page of [address, address + size). device: the
/// address is a device (buffer cache) address, logged whatever its range.
inline void Note(std::string_view writer, u64 address, u64 size, bool device = false) {
    if (!Enabled() || size == 0) {
        return;
    }
    const Range& range = WatchedRange();
    if (!device && (address + size <= range.low || address >= range.high)) {
        return;
    }
    static std::mutex mutex;
    static std::set<std::pair<std::string_view, u64>> seen;
    static u32 logged{};
    std::scoped_lock lock{mutex};
    for (u64 page = address >> 20; page <= (address + size - 1) >> 20; ++page) {
        if (logged >= 20000 || !seen.emplace(writer, page).second) {
            continue;
        }
        ++logged;
        LOG_INFO(HW_GPU, "Write watch: {} writes {} page {:#x} (write {:#x} +{:#x})", writer,
                 device ? "device" : "GPU", page << 20, address, size);
    }
}

/// Logs an image the texture cache creates in the watched range.
inline void NoteImage(u64 gpu_addr, u64 device_addr, bool unmapped, u32 format, u32 width,
                      u32 height, u64 size) {
    if (!Enabled() || gpu_addr < WatchedRange().low || gpu_addr >= WatchedRange().high) {
        return;
    }
    static std::atomic<u32> logged{};
    if (logged.fetch_add(1, std::memory_order_relaxed) < 20000) {
        LOG_INFO(HW_GPU,
                 "Write watch: image at GPU {:#x} device {:#x}{} format {} {}x{} {:#x} bytes",
                 gpu_addr, device_addr, unmapped ? " (UNMAPPED, fake address)" : "", format,
                 width, height, size);
    }
}

} // namespace VideoCommon::WriteWatch
