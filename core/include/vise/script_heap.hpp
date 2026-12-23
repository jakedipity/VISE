#pragma once

// The game's script heap: how the script runtime lays out the arrays scripts
// use, which of its heaps owns an object, and how to make a new array in one
// the way the game's own code does. The addresses come from the profile's
// hooks.text_messages (see vise::core::TextMessagesHook).
//
// The heap is garbage collected. A collection can move objects, and making an
// array can run one, so an address in the heap has to be found again after
// that.

#include <vise.h>
#include <vise/fault_guard.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace vise::core {

// The script runtime's functions and data, at their addresses in the running
// game (or fakes, in tests).
struct ScriptHeapGame {
    // What every script array starts with (the array type).
    const void* array_type = nullptr;
    const uint64_t* heap_base = nullptr;
    // script_heap::heap_count heap objects.
    void* const* heaps = nullptr;
    // Makes `heap` the calling thread's current heap; what was current goes
    // into `scope` (8 bytes) for leave_heap.
    void* (*enter_heap)(void* scope, int32_t heap) = nullptr;
    void (*leave_heap)(void* scope) = nullptr;
    // A new array in the current heap; capacity 0 means "as long as length".
    void* (*new_array)(uint32_t length, uint32_t capacity, void* element_class) = nullptr;
    // Take and give back the current heap's lock for the calling thread. The
    // collector waits for it, so nothing in that heap moves while it is held
    // (but for the collection new_array may run itself).
    void (*lock_heap)() = nullptr;
    void (*unlock_heap)() = nullptr;
};

// The script heap and the objects in it, as the game lays them out.
namespace script_heap {

// What the game's write barrier takes as the heap, from its base.
inline constexpr uint64_t span = 0x1000000ull;
// The young part, from its own base: [young, young + young_last].
inline constexpr uint64_t young_last = 0x1FFFFFull;
// One card byte covers this many bytes of heap (as a shift).
inline constexpr unsigned card_shift = 9u;
inline constexpr std::size_t heap_count = 3u;
// Old objects sit in blocks of this size; a block starts with a header.
inline constexpr uint64_t block_size = 0x4000ull;
// Block header: the heap that owns the block, plus block_owner_bias.
inline constexpr std::size_t block_owner = 0x18u;
inline constexpr uint64_t block_owner_bias = 0x100ull;
// An object too big for a block has a header of its own in front of it. The
// 8 bytes before the object say how far back the header starts; the header
// holds the object's size (the low three bits are flags), the large-object
// space of the heap that owns it (a part of the heap object) and that
// distance again.
inline constexpr uint64_t large_header = 0x28ull; // the shortest such header
inline constexpr uint64_t large_header_max = 0x100ull;
inline constexpr std::size_t large_back = 8u;
inline constexpr std::size_t large_size = 0x08u;
inline constexpr std::size_t large_owner = 0x10u;
inline constexpr std::size_t large_distance = 0x20u;
inline constexpr uint64_t large_owner_bias = 0x10D8ull;
// Heap object: where its young objects go, and its own index.
inline constexpr std::size_t heap_young_begin = 0x48u;
inline constexpr std::size_t heap_young_end = 0x50u;
inline constexpr std::size_t heap_index = 0x3988u;

// Any object starts with its class; a class holds its type id.
inline constexpr std::size_t class_type_id = 0x10u;

// Array: class (always the array type), length, capacity, element size,
// flags, element class, then the elements.
inline constexpr std::size_t array_length = 0x08u;
inline constexpr std::size_t array_capacity = 0x0Cu;
inline constexpr std::size_t array_element_size = 0x10u;
inline constexpr std::size_t array_element_class = 0x20u;
inline constexpr std::size_t array_elements = 0x28u;

// List: class, items array, size, version.
inline constexpr std::size_t list_items = 0x08u;
inline constexpr std::size_t list_size = 0x10u;    // u32
inline constexpr std::size_t list_version = 0x14u; // u32

// No address a caller reads or writes is zero: each one was found inside
// the script heap. GCC and Clang are told so, with a trap for zero: a
// sanitizer puts a null check in front of memcpy, and the path that check
// leaves, with the address zero, makes GCC warn about a copy to address zero
// (-Wstringop-overflow). A trap ends that path without a value, so no zero
// flows on into later addresses either. The game's build (MSVC) copies as it
// always did: a bad address faults there and the fault guard catches it.
inline void* heap_address(uint64_t address) noexcept
{
#if defined(__GNUC__)
    if (address == 0u)
        __builtin_trap();
#endif
    return reinterpret_cast<void*>(static_cast<uintptr_t>(address));
}

template <class T>
T load(uint64_t address) noexcept
{
    T value;
    std::memcpy(&value, heap_address(address), sizeof(value));
    return value;
}

template <class T>
void store(uint64_t address, T value) noexcept
{
    std::memcpy(heap_address(address), &value, sizeof(value));
}

inline uint64_t address_of(const void* object) noexcept
{
    return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(object));
}

// The game's write barrier, for after `value` was stored in the field `slot`:
// a young object stored in the heap marks the card of the field it went in, or
// the next young collection would not see it. `heap` and `young` are where the
// heap and its young part start.
inline void mark_card(uint64_t slot, uint64_t value, uint64_t heap, uint64_t young,
                      uint8_t* cards) noexcept
{
    if (value >= young && value - young <= young_last && slot >= heap && slot - heap < span)
        cards[(slot - heap) >> card_shift] = 1u;
}

// The part of the script heap that one call reads: [base, end).
struct Heap {
    uint64_t base = 0u;
    uint64_t end = 0u;

    bool holds(uint64_t address, uint64_t bytes) const noexcept
    {
        return address >= base && address <= end && bytes <= end - address;
    }
};

// The heap that owns `object`, which is `bytes` long: the one whose young
// part it is in, the one whose large-object space the header in front of it
// names (an object too big for a block), or the owner in the header of its
// block. -1 when that is none of the game's heaps.
inline int32_t owner_of(const ScriptHeapGame& game, const Heap& heap, uint64_t object,
                        uint64_t bytes)
{
    std::array<uint64_t, heap_count> heaps{};
    for (std::size_t i = 0; i < heaps.size(); ++i) {
        heaps[i] = address_of(game.heaps[i]);
        if (heaps[i] == 0u)
            return -1;
    }
    const auto checked = [&](std::size_t i) {
        return load<uint32_t>(heaps[i] + heap_index) == i ? static_cast<int32_t>(i) : -1;
    };
    for (std::size_t i = 0; i < heaps.size(); ++i) {
        if (object >= load<uint64_t>(heaps[i] + heap_young_begin) &&
            object < load<uint64_t>(heaps[i] + heap_young_end))
            return checked(i);
    }
    // Too big for a block: the 8 bytes before it say where its header starts,
    // and the header has its size and its heap's large-object space. Nothing
    // in a block looks like that by chance.
    if (object >= large_back && heap.holds(object - large_back, large_back)) {
        const uint64_t back = load<uint64_t>(object - large_back);
        if (back >= large_header && back <= large_header_max && (back & 7u) == 0u &&
            object >= back && heap.holds(object - back, back) &&
            load<uint64_t>(object - back + large_distance) == back &&
            (load<uint64_t>(object - back + large_size) & ~uint64_t{7u}) ==
                ((bytes + 7u) & ~uint64_t{7u})) {
            const uint64_t space = load<uint64_t>(object - back + large_owner);
            for (std::size_t i = 0; i < heaps.size(); ++i) {
                if (space == heaps[i] + large_owner_bias)
                    return checked(i);
            }
            return -1;
        }
    }
    const uint64_t block = object & ~(block_size - 1u);
    if (!heap.holds(block, block_owner + sizeof(uint64_t)))
        return -1;
    const uint64_t owner = load<uint64_t>(block + block_owner) - block_owner_bias;
    for (std::size_t i = 0; i < heaps.size(); ++i) {
        if (heaps[i] == owner)
            return checked(i);
    }
    return -1;
}

// An object of `bytes` in the heap, aligned like every object.
inline bool object_at(const Heap& heap, uint64_t object, uint64_t bytes)
{
    return object != 0u && (object & 7u) == 0u && heap.holds(object, bytes);
}

// An array in the heap whose elements are `element_size` bytes, all of it.
inline bool array_at(const Heap& heap, uint64_t array_type, uint64_t array, uint64_t element_size)
{
    if (!object_at(heap, array, array_elements) || load<uint64_t>(array) != array_type ||
        load<uint64_t>(array + array_element_size) != element_size)
        return false;
    const uint32_t length = load<uint32_t>(array + array_length);
    const uint32_t capacity = load<uint32_t>(array + array_capacity);
    return length <= capacity &&
           heap.holds(array, array_elements + uint64_t{capacity} * element_size);
}

// An array the game just made: in the heap, `length` long, of the element
// class asked for.
inline bool made_array(uint64_t array_type, const Heap& heap, uint64_t array, uint32_t length,
                       uint64_t element_size, uint64_t element_class)
{
    return array_at(heap, array_type, array, element_size) &&
           load<uint32_t>(array + array_length) == length &&
           heap.holds(array, array_elements + uint64_t{length} * element_size) &&
           load<uint64_t>(array + array_element_class) == element_class;
}

// One stay in a heap (see in_heap), and the array made there.
struct HeapCall {
    const ScriptHeapGame* game = nullptr;
    // What enter_heap saves and leave_heap puts back; the game uses 8 bytes.
    alignas(8) std::array<int32_t, 4> scope{};
    int32_t heap = 0;
    uint32_t length = 0u;
    void* element_class = nullptr;
    void* array = nullptr;
};

inline void enter_thunk(void* user)
{
    auto& call = *static_cast<HeapCall*>(user);
    call.game->enter_heap(call.scope.data(), call.heap);
}

inline void new_array_thunk(void* user)
{
    auto& call = *static_cast<HeapCall*>(user);
    call.array = call.game->new_array(call.length, 0u, call.element_class);
}

inline void leave_thunk(void* user)
{
    auto& call = *static_cast<HeapCall*>(user);
    call.game->leave_heap(call.scope.data());
}

inline void lock_thunk(void* user)
{
    static_cast<HeapCall*>(user)->game->lock_heap();
}

inline void unlock_thunk(void* user)
{
    static_cast<HeapCall*>(user)->game->unlock_heap();
}

// Makes `heap` the current heap and takes its lock for as long as `body`
// runs, the way the game's own code does around what it makes for scripts,
// and gives both back whatever happened in between. `on_fault(step, target,
// report)` is told about a game function that faulted.
template <class OnFault, class Body>
vise_status_t in_heap(HeapCall& call, OnFault&& on_fault, Body&& body) noexcept
{
    const ScriptHeapGame& game = *call.game;
    const FaultReport entered = invoke_guarded(enter_thunk, &call);
    if (entered.faulted) {
        on_fault("enter_heap", reinterpret_cast<const void*>(game.enter_heap), entered);
        return VISE_ERR_INTERNAL;
    }

    // The heap's lock is held from here until everything has changed. The
    // collector waits for it, so the only collections that can move anything
    // meanwhile are those that making an array or an object runs itself.
    vise_status_t status = VISE_OK;
    const FaultReport locked = invoke_guarded(lock_thunk, &call);
    if (locked.faulted) {
        on_fault("lock_heap", reinterpret_cast<const void*>(game.lock_heap), locked);
        status = VISE_ERR_INTERNAL;
    } else {
        status = body();
        const FaultReport unlocked = invoke_guarded(unlock_thunk, &call);
        if (unlocked.faulted) {
            on_fault("unlock_heap", reinterpret_cast<const void*>(game.unlock_heap), unlocked);
            status = VISE_ERR_INTERNAL;
        }
    }

    const FaultReport left = invoke_guarded(leave_thunk, &call);
    if (left.faulted) {
        on_fault("leave_heap", reinterpret_cast<const void*>(game.leave_heap), left);
        status = VISE_ERR_INTERNAL;
    }
    return status;
}

} // namespace script_heap

} // namespace vise::core
