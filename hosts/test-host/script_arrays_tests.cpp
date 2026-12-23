// host->replace_script_array driven with a small fake script heap: every array
// in blocks of its own, owned by one of the three heaps. How owners are found
// for the other kinds of object is covered in text_messages_tests.cpp.

#include <vise/script_arrays.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace vise::core;
namespace sh = vise::core::script_heap;

#define CHECK(...)                                                                \
    do {                                                                          \
        if (!(__VA_ARGS__)) {                                                     \
            std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #__VA_ARGS__); \
            return false;                                                         \
        }                                                                         \
    } while (false)

using Items = std::vector<uint32_t>;
using Calls = std::vector<std::string>;

const int array_type = 0;
const int hash_class = 0;
constexpr std::size_t array_blocks = 2u; // room for script_array_max_items

struct Fake {
    // All the game takes as the heap, so that nothing else can be in it.
    std::vector<std::byte> memory = std::vector<std::byte>(sh::span + sh::block_size);
    std::vector<std::byte> heap_objects[sh::heap_count];
    void* heaps[sh::heap_count] = {};
    uint64_t base = 0u;
    uint64_t next_block = 0u;
    uint64_t known_end = 0u; // of the heap, before the last array was made
    bool thread_ok = true;
    int current_heap = -1;
    bool locked = false;
    enum { makes_it, no_memory, wrong_length, faults } new_array = makes_it;
    Calls calls;
    Calls reports;
    uint64_t variable = 0u; // the script's, outside the heap
};
Fake g;

uint64_t make_array(int heap, uint64_t item_size, uint32_t length)
{
    const uint64_t block = g.next_block;
    g.next_block += array_blocks * sh::block_size;
    sh::store<uint64_t>(block + sh::block_owner,
                        sh::address_of(g.heaps[heap]) + sh::block_owner_bias);
    const uint64_t array = block + 0x40u;
    sh::store<uint64_t>(array, sh::address_of(&array_type));
    sh::store<uint32_t>(array + sh::array_length, length);
    sh::store<uint32_t>(array + sh::array_capacity, length);
    sh::store<uint64_t>(array + sh::array_element_size, item_size);
    sh::store<uint64_t>(array + sh::array_element_class, sh::address_of(&hash_class));
    return array;
}

void* enter_heap(void* scope, int32_t heap)
{
    std::memcpy(scope, &g.current_heap, sizeof(g.current_heap));
    g.current_heap = heap;
    g.calls.push_back("enter " + std::to_string(heap));
    return scope;
}

void leave_heap(void* scope)
{
    std::memcpy(&g.current_heap, scope, sizeof(g.current_heap));
    g.calls.push_back("leave");
}

void lock_heap()
{
    g.locked = true;
    g.calls.push_back("lock");
}

void unlock_heap()
{
    g.locked = false;
    g.calls.push_back("unlock");
}

void* new_array(uint32_t length, uint32_t capacity, void* element_class)
{
    const bool as_expected = g.locked && capacity == 0u && element_class == &hash_class;
    g.calls.push_back((as_expected ? "new " : "bad new ") + std::to_string(length));
    if (g.new_array == Fake::no_memory)
        return nullptr;
    if (g.new_array == Fake::faults) {
        const volatile uintptr_t addr = 0x40u; // volatile: GCC rejects a constant one
        *reinterpret_cast<volatile int*>(addr) = 1;
    }
    if (g.new_array == Fake::wrong_length)
        ++length;
    return sh::heap_address(make_array(g.current_heap, 4u, length));
}

void set_up(ScriptArrays& arrays)
{
    g = Fake{};
    g.base = (sh::address_of(g.memory.data()) + sh::block_size - 1u) & ~(sh::block_size - 1u);
    g.next_block = g.known_end = g.base;
    for (std::size_t i = 0; i < sh::heap_count; ++i) {
        g.heap_objects[i].resize(sh::heap_index + 8u);
        g.heaps[i] = g.heap_objects[i].data();
        sh::store<uint32_t>(sh::address_of(g.heaps[i]) + sh::heap_index,
                            static_cast<uint32_t>(i));
    }
    arrays.game = {&array_type, &g.base,    g.heaps,    &enter_heap,
                   &leave_heap, &new_array, &lock_heap, &unlock_heap};
    arrays.thread_ready = []() noexcept { return g.thread_ok; };
    arrays.readable_from = [](uint64_t address, std::size_t max) noexcept -> std::size_t {
        if (address < 0x10000u)
            return 0u;
        if (address == g.base)
            return std::min<std::size_t>(max, g.known_end - g.base);
        return max;
    };
    arrays.on_fault = [](const char* step, const void*, const FaultReport& report) noexcept {
        g.reports.push_back(std::string(step) + (report.faulted ? " faulted" : " unexpected"));
    };
}

vise_status_t replace(ScriptArrays& arrays, const Items& items)
{
    g.known_end = g.next_block;
    return replace_script_array(arrays, &g.variable, items.data(),
                                static_cast<uint32_t>(items.size()));
}

Items in_variable()
{
    Items items(sh::load<uint32_t>(g.variable + sh::array_length));
    for (std::size_t i = 0; i < items.size(); ++i)
        items[i] = sh::load<uint32_t>(g.variable + sh::array_elements + 4u * i);
    return items;
}

bool test_replaces()
{
    ScriptArrays arrays;
    set_up(arrays);
    const uint64_t old = g.variable = make_array(1, 4u, 2u);
    CHECK(replace(arrays, {7u, 8u, 9u}) == VISE_OK);
    CHECK(g.variable != old && in_variable() == Items{7u, 8u, 9u});
    CHECK(g.calls == Calls{"enter 1", "lock", "new 3", "unlock", "leave"});
    CHECK(replace(arrays, {}) == VISE_OK && in_variable().empty());
    const Items longest(script_array_max_items, 5u);
    CHECK(replace(arrays, longest) == VISE_OK && in_variable() == longest);
    CHECK(g.current_heap == -1 && g.reports.empty());
    return true;
}

// Nothing in the game is called, the variable stays as it was, and later calls
// still work.
bool test_refuses()
{
    ScriptArrays arrays;
    set_up(arrays);
    const uint32_t item = 7u;
    CHECK(replace(arrays, {item}) == VISE_ERR_NOT_FOUND); // no array yet
    g.variable = make_array(1, 8u, 2u);
    CHECK(replace(arrays, {item}) == VISE_ERR_NOT_FOUND); // items of another size

    const uint64_t array = g.variable = make_array(1, 4u, 2u);
    const auto pointer = [](uint64_t address) {
        return reinterpret_cast<uint64_t*>(static_cast<uintptr_t>(address));
    };
    const uint64_t variable = sh::address_of(&g.variable);
    for (const uint64_t bad : {uint64_t{0u}, uint64_t{16u}, variable + 4u})
        CHECK(replace_script_array(arrays, pointer(bad), &item, 1u) == VISE_ERR_INVALID_ARG);
    for (const uint64_t bad : {uint64_t{0u}, uint64_t{16u}, array + sh::array_elements}) {
        const auto* items = reinterpret_cast<const uint32_t*>(pointer(bad));
        CHECK(replace_script_array(arrays, &g.variable, items, 1u) == VISE_ERR_INVALID_ARG);
    }
    CHECK(replace(arrays, Items(script_array_max_items + 1u)) == VISE_ERR_INVALID_ARG);

    const uint64_t field = g.next_block + 0x40u; // of an object in the heap
    sh::store<uint64_t>(field, array);
    CHECK(replace_script_array(arrays, pointer(field), &item, 1u) == VISE_ERR_NOT_SUPPORTED);

    g.thread_ok = false;
    CHECK(replace(arrays, {item}) == VISE_ERR_UNAVAILABLE);
    g.thread_ok = true;
    CHECK(g.calls.empty() && g.variable == array && sh::load<uint64_t>(field) == array);
    CHECK(replace(arrays, {item}) == VISE_OK);
    return true;
}

// The heap and its lock are given back and the variable stays as it was. Only
// running out of memory leaves the function on.
bool test_failures()
{
    ScriptArrays arrays;
    set_up(arrays);
    const uint64_t array = g.variable = make_array(1, 4u, 2u);
    g.new_array = Fake::no_memory;
    CHECK(replace(arrays, {7u}) == VISE_ERR_OUT_OF_MEMORY && g.reports.empty());
    g.new_array = Fake::wrong_length;
    CHECK(replace(arrays, {7u}) == VISE_ERR_INTERNAL);
    CHECK(g.reports == Calls{"new_array unexpected"});
    CHECK(g.variable == array && !g.locked && g.current_heap == -1);
    g.new_array = Fake::makes_it;
    CHECK(replace(arrays, {7u}) == VISE_ERR_UNAVAILABLE);
    return true;
}

#if (defined(_WIN32) && defined(_MSC_VER)) || defined(__linux__)
bool test_fault()
{
    ScriptArrays arrays;
    set_up(arrays);
    const uint64_t array = g.variable = make_array(1, 4u, 2u);
    g.new_array = Fake::faults;
    CHECK(replace(arrays, {7u}) == VISE_ERR_INTERNAL);
    CHECK(g.calls == Calls{"enter 1", "lock", "new 1", "unlock", "leave"});
    CHECK(g.reports == Calls{"new_array faulted"} && g.variable == array);
    CHECK(replace(arrays, {7u}) == VISE_ERR_UNAVAILABLE);
    return true;
}
#endif

} // namespace

int main()
{
    bool ok = test_replaces();
    ok = test_refuses() && ok;
    ok = test_failures() && ok;
#if (defined(_WIN32) && defined(_MSC_VER)) || defined(__linux__)
    ok = test_fault() && ok;
#endif
    if (ok)
        std::puts("script arrays: all tests passed");
    return ok ? 0 : 1;
}
