#include <vise/script_arrays.hpp>

#include <algorithm>
#include <cstring>

namespace vise::core {
namespace {

namespace sh = script_heap;

constexpr uint64_t item_bytes = sizeof(uint32_t);

struct Replace {
    const ScriptHeapGame* game = nullptr;
    sh::Heap heap{};
    uint64_t variable = 0u;
    const uint32_t* items = nullptr;
    uint32_t count = 0u;
    // The array the variable holds.
    uint64_t element_class = 0u;
    int32_t owner = -1; // the heap it is in; -1 when there is no such array
    // The one that takes its place.
    uint64_t made = 0u;
    bool done = false;
};

void read_thunk(void* user)
{
    auto& call = *static_cast<Replace*>(user);
    const uint64_t array = sh::load<uint64_t>(call.variable);
    if (!sh::array_at(call.heap, sh::address_of(call.game->array_type), array, item_bytes))
        return;
    const uint32_t capacity = sh::load<uint32_t>(array + sh::array_capacity);
    call.element_class = sh::load<uint64_t>(array + sh::array_element_class);
    call.owner = sh::owner_of(*call.game, call.heap, array,
                              sh::array_elements + uint64_t{capacity} * item_bytes);
}

// Fills the new array and points the variable at it, or writes nothing when
// the array is not what was asked for.
void write_thunk(void* user)
{
    auto& call = *static_cast<Replace*>(user);
    if (!sh::made_array(sh::address_of(call.game->array_type), call.heap, call.made, call.count,
                        item_bytes, call.element_class))
        return;
    if (call.count != 0u)
        std::memcpy(sh::heap_address(call.made + sh::array_elements), call.items,
                    static_cast<std::size_t>(call.count * item_bytes));
    // The variable is outside the heap, so there is no card to mark: the
    // collector looks through a script's variables itself.
    sh::store<uint64_t>(call.variable, call.made);
    call.done = true;
}

bool is_set_up(const ScriptArrays& arrays) noexcept
{
    const ScriptHeapGame& game = arrays.game;
    return arrays.thread_ready && arrays.readable_from && game.array_type && game.heap_base &&
           game.heaps && game.enter_heap && game.leave_heap && game.new_array && game.lock_heap &&
           game.unlock_heap;
}

} // namespace

vise_status_t replace_script_array(ScriptArrays& arrays, uint64_t* variable,
                                   const uint32_t* items, uint32_t count) noexcept
{
    const uint64_t at = sh::address_of(variable);
    const std::size_t bytes = static_cast<std::size_t>(count * item_bytes);
    if (at == 0u || (at & 7u) != 0u || (!items && count != 0u) || count > script_array_max_items)
        return VISE_ERR_INVALID_ARG;
    if (!is_set_up(arrays) || arrays.disabled.load(std::memory_order_acquire) ||
        !arrays.thread_ready())
        return VISE_ERR_UNAVAILABLE;
    const ScriptHeapGame& game = arrays.game;
    // Asked before anything else, so that a heap that has grown is seen.
    const uint64_t base = *game.heap_base;
    const uint64_t end = base + std::min<uint64_t>(arrays.readable_from(base, sh::span), sh::span);
    // A plugin's bad pointer is its own error, not a fault that turns this off
    // for every other plugin.
    if (arrays.readable_from(at, sizeof(uint64_t)) < sizeof(uint64_t) ||
        (count != 0u && arrays.readable_from(sh::address_of(items), bytes) < bytes))
        return VISE_ERR_INVALID_ARG;

    Replace replace{};
    replace.game = &game;
    replace.heap = {base, end};
    replace.variable = at;
    replace.items = items;
    replace.count = count;
    // Making the array can run a collection, which moves what is in the heap:
    // the items, or the object the variable is a field of.
    const auto on_heap = [base](uint64_t address) { return address - base < sh::span; };
    if (count != 0u && on_heap(sh::address_of(items)))
        return VISE_ERR_INVALID_ARG;
    if (on_heap(at))
        return VISE_ERR_NOT_SUPPORTED;

    const auto turn_off = [&arrays](const char* step, const void* target,
                                    const FaultReport& report) noexcept {
        arrays.disabled.store(true, std::memory_order_release);
        if (arrays.on_fault)
            arrays.on_fault(step, target, report);
    };
    const FaultReport read = invoke_guarded(read_thunk, &replace);
    if (read.faulted) {
        turn_off("read", variable, read);
        return VISE_ERR_INTERNAL;
    }
    if (replace.owner < 0)
        return VISE_ERR_NOT_FOUND;

    sh::HeapCall call{};
    call.game = &game;
    call.heap = replace.owner;
    call.length = count;
    call.element_class = reinterpret_cast<void*>(static_cast<uintptr_t>(replace.element_class));
    return sh::in_heap(call, turn_off, [&]() noexcept -> vise_status_t {
        const void* const new_array = reinterpret_cast<const void*>(game.new_array);
        const FaultReport made = invoke_guarded(sh::new_array_thunk, &call);
        if (made.faulted) {
            turn_off("new_array", new_array, made);
            return VISE_ERR_INTERNAL;
        }
        if (!call.array)
            return VISE_ERR_OUT_OF_MEMORY;
        replace.made = sh::address_of(call.array);
        // The heap may have grown for it, past the end found above.
        const std::size_t made_bytes = sh::array_elements + bytes;
        if (on_heap(replace.made) && arrays.readable_from(replace.made, made_bytes) == made_bytes)
            replace.heap.end = std::max(end, replace.made + made_bytes);
        const FaultReport wrote = invoke_guarded(write_thunk, &replace);
        if (replace.done)
            return VISE_OK;
        turn_off(wrote.faulted ? "write" : "new_array", new_array, wrote);
        return VISE_ERR_INTERNAL;
    });
}

} // namespace vise::core
