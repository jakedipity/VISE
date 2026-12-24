// When VISE's old copies of a game table are freed, and which never are.
#include "../src/native_clothing_memory.hpp"

#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <vector>

using namespace vise::core::native_clothing;

namespace {

int g_failures = 0;

void check(bool condition, const char* expr, int line)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL [line %d]: %s\n", line, expr);
        ++g_failures;
    }
}
#define CHECK(expr) check((expr), #expr, __LINE__)

std::vector<void*> g_freed;
void release(void* array) { g_freed.push_back(array); }
void faulty_release(void* array)
{
    if (array)
        throw 1;
}

struct Header {
    uint8_t* data;
    uint16_t count, cap;
};

// A table the way the game holds one: a pointer to its owner, which has a header.
struct Table {
    alignas(8) Header header{};
    uint8_t* owner = reinterpret_cast<uint8_t*>(&header);

    bool put(uint8_t* fresh, uint16_t count, bool free_replaced = true)
    {
        return publish_array(reinterpret_cast<uintptr_t>(&owner), owner, reinterpret_cast<uint8_t*>(&header), fresh,
                             count, header.data, header.count, true, free_replaced);
    }
};

void passes(uint32_t count)
{
    while (count-- != 0u)
        (void)free_replaced_arrays(&release);
}

bool freed_only(std::initializer_list<uint8_t*> arrays)
{
    return g_freed == std::vector<void*>(arrays.begin(), arrays.end());
}

} // namespace

int main()
{
    alignas(16) uint8_t game[16]{}, other[16]{}, a[16]{}, b[16]{}, c[16]{}, d[16]{};

    // Ours goes after ten passes. The game's own and the current one stay.
    Table table;
    table.header = {game, 1u, 1u};
    CHECK(table.put(a, 2u));
    passes(replaced_array_passes * 2u);
    CHECK(freed_only({}));
    CHECK(table.put(b, 3u));
    passes(4u);
    CHECK(table.put(c, 4u)); // each waits its own ten
    passes(replaced_array_passes - 5u);
    CHECK(freed_only({}));
    passes(1u);
    CHECK(freed_only({a}));
    passes(4u);
    CHECK(freed_only({a, b}));
    passes(replaced_array_passes * 2u);
    CHECK(freed_only({a, b}));
    CHECK(table.header.data == c && table.header.count == 4u);

    // Another catalog built on ours and may put it back, so ours stays.
    g_freed.clear();
    table.header = {other, 5u, 5u};
    CHECK(table.put(d, 6u));
    passes(replaced_array_passes * 2u);
    CHECK(freed_only({}));
    restore_arrays(false);
    CHECK(table.header.data == other && table.header.count == 5u);
    table.header = {c, 4u, 4u};
    restore_arrays();
    CHECK(table.header.data == game && table.header.count == 1u && table.header.cap == 1u);

    // Tables the game may keep pointers into don't ask for it.
    Table kept;
    kept.header = {game, 1u, 1u};
    CHECK(kept.put(a, 2u, false) && kept.put(b, 3u, false));
    passes(replaced_array_passes * 2u);
    CHECK(freed_only({}));
    restore_arrays();

    // More than can wait at once: the rest is counted and never freed.
    for (std::size_t i = 0u; i < replaced_arrays.size() + 2u; ++i)
        free_later(a);
    CHECK(replaced_arrays_lost == 2u);
    passes(replaced_array_passes);
    CHECK(g_freed.size() == replaced_arrays.size());
    free_later(b);
    CHECK(replaced_arrays_lost == 2u);
    passes(replaced_array_passes);
    CHECK(g_freed.size() == replaced_arrays.size() + 1u && g_freed.back() == b);
    g_freed.clear();

    // A free that never came back isn't tried again.
    Table faulty;
    faulty.header = {game, 1u, 1u};
    CHECK(faulty.put(a, 2u) && faulty.put(b, 3u));
    passes(replaced_array_passes - 1u);
    bool faulted = false;
    try {
        (void)free_replaced_arrays(&faulty_release);
    } catch (int) {
        faulted = true;
    }
    CHECK(faulted);
    passes(replaced_array_passes * 2u);
    CHECK(freed_only({}));
    return g_failures == 0 ? 0 : 1;
}
