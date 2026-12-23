#pragma once

// host->replace_script_array (ABI 1.11, "script_arrays" capability): put a new
// script array in place of the one a native answered with.
//
// Many of the game's natives answer with an array: they make one on the
// script heap, exactly as long as the answer, and store its address in a
// variable of the script that asked. A plugin that hooks such a native can
// change the items, but not how many there are. VISE has the script runtime
// make an array of the new length and the same element class, in the heap of
// the old one, and points the script's variable at it. The old array is left
// to the collector, which frees the new one too once no script uses it.

#include <vise.h>
#include <vise/fault_guard.hpp>
#include <vise/script_heap.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace vise::core {

inline constexpr uint32_t script_array_max_items = 4096u;

// What replacing needs at run time.
struct ScriptArrays {
    ScriptHeapGame game{};
    // True on a thread where the game's functions may be called (the game
    // script thread). Required.
    bool (*thread_ready)() noexcept = nullptr;
    // How many bytes from `address` on are readable memory of one allocation,
    // `max` at most. An answer below `max` can be out of date: only the first
    // call in a second looks again. Required.
    std::size_t (*readable_from)(uint64_t address, std::size_t max) noexcept = nullptr;
    // Told what turned it off: a fault in a step, or (not faulted) an array
    // that is not what was asked for. Optional.
    void (*on_fault)(const char* step, const void* target, const FaultReport& report) noexcept =
        nullptr;
    // Set after any fault: every call is then refused.
    std::atomic<bool> disabled{false};
};

// See vise_host_api_v1::replace_script_array.
vise_status_t replace_script_array(ScriptArrays& arrays, uint64_t* variable,
                                   const uint32_t* items, uint32_t count) noexcept;

} // namespace vise::core
