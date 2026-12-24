// Exercise the registered natives, the source-list hook and the shared array
// journal on a sparse image with the checked 1.0.2.1 instructions.
#include <vise/native_items.hpp>
#include <vise/native_store.hpp>

#include <cstdio>

#if defined(_WIN32) && defined(_MSC_VER) && defined(_M_X64)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace {

using namespace vise::core;

void check(bool ok, const char* expr, int line)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL [line %d]: %s\n", line, expr);
        std::exit(1);
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

constexpr uint64_t cost_set = 0x5649534549435354ull;
constexpr uint64_t cost_clear = 0x564953454943434Cull;
constexpr uint64_t store_add = 0x5649534553544941ull;
constexpr uint64_t store_info = 0x5649534553544946ull;
constexpr uint64_t item_add = 0x5649534549494144ull;
constexpr uint64_t text_set = 0x5649534554585354ull;
constexpr uint32_t image_size = 0x0ABBA000u;
constexpr uintptr_t source_rva = 0x03E9B220u;
constexpr uintptr_t reader_rva = 0x01907320u;
constexpr uintptr_t slot_rva = 0x0ABB9AA8u;
constexpr uintptr_t alloc_rva = 0x04D9C140u;
constexpr uintptr_t text_rva = 0x0375D280u;
constexpr uint32_t cash = 0x7C407083u;

struct alignas(8) Currency {
    uint32_t hash = cash;
    uint32_t amount = 100u;
};

struct Variant {
    uint32_t id;
    uint32_t metadata[3]{};
    Currency* currency;
    uint16_t count = 1, cap = 1;
    uint32_t padding = 0;
    void* unlocks = nullptr;
    uint16_t requirements = 0, capacity = 0;
    uint32_t tail = 0;
};

struct Record {
    uint32_t hash;
    uint32_t tag = 0x12345678u;
    uint64_t metadata[2]{1u, 2u};
    Variant* variant;
    uint16_t count = 1, cap = 2;
    uint32_t tail = 0xAABBCCDDu;
};

struct Database {
    uint8_t prefix[0x30]{};
    Record* records = nullptr;
    uint16_t count = 0, cap = 0;

    const Record& at(uint32_t hash) const
    {
        for (uint16_t i = 0; i < count; ++i) {
            if (records[i].hash == hash)
                return records[i];
        }
        CHECK(false);
        return records[0];
    }

    uint32_t amount(uint32_t hash) const { return at(hash).variant->currency->amount; }

    void expect(std::initializer_list<uint32_t> keys) const
    {
        CHECK(count == keys.size() && cap >= count);
        std::size_t i = 0;
        for (auto key : keys)
            CHECK(records[i++].hash == key);
    }
};

static_assert(sizeof(Record) == 0x28 && sizeof(Variant) == 0x30);
static_assert(offsetof(Database, records) == 0x30 && offsetof(Database, count) == 0x38);

struct Stock {
    Currency money, other{0xDEADu, 20u};
    Variant a{11u, {}, &money}, b{22u, {}, &other}, c{33u, {}, &money};
    Record records[3]{{10u, 1u, {1u, 2u}, &a}, {30u, 2u, {3u, 4u}, &b}, {50u, 3u, {5u, 6u}, &c}};
};

bool thread_ready = true;
bool refuse_alloc = false;
alignas(16) std::array<uint8_t, 262144> arena{};
std::size_t used = 0u;

// The checked allocator prologue swaps its two arguments.
void* allocate(uint64_t size, uint64_t align)
{
    CHECK(align == 16u);
    if (refuse_alloc)
        return nullptr;
    CHECK(size <= arena.size() - used);
    auto* p = arena.data() + used;
    used += (size + 15u) & ~uint64_t{15u};
    return p;
}

void put(uint8_t* base, uintptr_t offset, std::initializer_list<uint8_t> bytes)
{
    CHECK(::VirtualAlloc(base + offset, bytes.size(), MEM_COMMIT, PAGE_EXECUTE_READWRITE) != nullptr);
    std::memcpy(base + offset, bytes.begin(), bytes.size());
}

template <typename T>
void write(uint8_t* p, T value)
{
    std::memcpy(p, &value, sizeof(value));
}

bool ready() noexcept { return thread_ready; }

void install_allocator(uint8_t* base)
{
    put(base, alloc_rva, {0x48, 0x89, 0xC8, 0x48, 0x89, 0xD1, 0x48, 0x89, 0xC2, 0xE9, 0, 0, 0, 0,
                          0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0});
    write(base + alloc_rva + 16u, &allocate);
}

void install_items(uint8_t* base, NativeRegistry& registry)
{
    // Only hash 10 has item info. The lookup calls a gate that returns
    // manager + 8 for that key, then unwinds its checked prologue.
    put(base, 0x00B1ED80u, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xD6, 0x48, 0x89, 0xCF, 0xE8, 0x80, 0xFB,
                           0xE1, 0xFF, 0x48, 0x83, 0xC4, 0x28, 0x5F, 0x5E, 0xC3});
    put(base, 0x0093E910u, {0x31, 0xC0, 0x83, 0xFA, 10, 0x75, 4, 0x48, 0x8D, 0x41, 8, 0xC3});
    put(base, 0x02EBAE30u, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x79, 0x60});
    put(base, 0x05416470u, {0x48, 0x83, 0x3A, 0x00, 0x74, 0x18, 0x48, 0x83, 0x7A, 0x08, 0x00, 0x49, 0x89, 0xD0,
                            0x74, 0x0E});
    put(base, 0x01791CF0u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC,
                            0x30});
    put(base, 0x02EDE700u, {0x48, 0x8B, 0x05, 0, 0, 0, 0, 0x48, 0x85, 0xC0, 0x74, 0x0B, 0x8B, 0x88, 0x9C, 0x00});
    put(base, 0x0ABB75A0u, {0});
    put(base, 0, {10});
    write(base + 0x0ABB75A0u, base);
    CHECK(register_native_items(registry, reinterpret_cast<uintptr_t>(base), image_size, ready, nullptr) == VISE_OK);
}

int32_t copy_price(uint32_t hash, uint32_t template_hash)
{
    PriceCopy copy{hash, template_hash};
    native_store_copy_prices({&copy, 1u});
    return copy.result;
}

void run(bool mismatch)
{
    auto* base = static_cast<uint8_t*>(::VirtualAlloc(nullptr, image_size, MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    CHECK(base);
    NativeRegistry registry;
    if (!mismatch)
        install_items(base, registry);
    // The unhooked source query returns false.
    put(base, source_rva, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x20,
                           0x31, 0xC0, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0x5D, 0x5F, 0x5E, 0x41, 0x5E, 0xC3});
    put(base, reader_rva, {0x56, 0x57, 0x53, 0x85, 0xD2, 0x0F, 0x88, 0xCE, 0, 0, 0, 0x48, 0x8B, 0x05});
    write(base + reader_rva + 14u, static_cast<int32_t>(slot_rva - reader_rva - 18u + (mismatch ? 8u : 0u)));
    install_allocator(base);
    put(base, slot_rva, {0});
    put(base, 0x0ABB8E50u, {0});
    CHECK(register_native_store(registry, reinterpret_cast<uintptr_t>(base), image_size, ready, nullptr) == VISE_OK);
    CHECK(registry.find_hash_by_name("VISE::_ITEM_COST_SET") == cost_set);
    CHECK(registry.find_hash_by_name("VISE::_ITEM_COST_CLEAR") == cost_clear);
    const auto call = [&](uint64_t hash, std::initializer_list<uint64_t> args) {
        NativeCallContext ctx{};
        for (uint64_t arg : args)
            CHECK(ctx.push_u64(arg));
        CHECK(registry.invoke(hash, ctx) == VISE_OK);
        CHECK(ctx.return_count == 1u);
        return static_cast<int32_t>(ctx.returns[0]);
    };
    if (mismatch) {
        CHECK(call(cost_set, {20, 50, 0}) == 4);
        CHECK(call(cost_clear, {20}) == 0);
        CHECK(copy_price(20, 10) == -2);
        shutdown_native_store();
        return;
    }

    NativeCallContext wrong{};
    CHECK(registry.invoke(cost_set, wrong) == VISE_ERR_INVALID_ARG);
    CHECK(registry.invoke(cost_clear, wrong) == VISE_ERR_INVALID_ARG);
    thread_ready = false;
    CHECK(call(cost_set, {20, 1, 0}) < 0);
    CHECK(call(cost_clear, {20}) < 0);
    CHECK(copy_price(20, 10) == -1);
    thread_ready = true;
    CHECK(call(cost_set, {0, 1, 0}) < 0);
    CHECK(call(cost_clear, {0}) < 0);
    CHECK(call(cost_set, {20, 10000001, 0}) < 0);
    CHECK(call(cost_set, {20, 0x100000001ull, 0}) < 0);
    CHECK(call(cost_clear, {20}) == 0);

    // No database, then an empty one. Cancel one pending entry and update
    // another before the first maintenance pass, with no store items at all.
    CHECK(call(cost_set, {5, 42, 0}) == 2);
    Database db;
    write(base + slot_rva, &db);
    CHECK(call(cost_clear, {5}) == 1);
    CHECK(call(cost_set, {20, 0, 50}) == 2);
    CHECK(call(cost_set, {20, 10000000, 50}) == 2);
    CHECK(copy_price(20, 10) == 2);
    CHECK(call(store_info, {20}) == -1);
    CHECK(base[source_rva] == 0x41);
    db.count = 1;
    CHECK(call(cost_set, {15, 55, 0}) < 0); // nonempty table with no backing array
    CHECK(call(cost_clear, {15}) == 0);
    Stock first;
    db = {{}, first.records, 3, 3};
    keep_native_store();
    db.expect({10, 20, 30, 50});
    CHECK(db.amount(20) == 10000000u);
    CHECK(db.at(20).variant->id == 33u);
    CHECK(db.at(20).variant->currency != &first.money);
    CHECK(db.at(20).count == 1 && db.at(20).cap == 1);
    CHECK(db.at(20).metadata[0] == 0 && db.at(20).metadata[1] == 0);
    const auto* before = db.records;
    const auto* variant = db.at(20).variant;
    const auto allocated = used;
    CHECK(call(cost_set, {20, 0, 0}) == 1);
    CHECK(db.amount(20) == 0 && db.records == before && db.at(20).variant == variant);
    CHECK(used == allocated && first.money.amount == 100);
    CHECK(call(cost_set, {20, 700, 50}) == 1);
    CHECK(call(cost_set, {20, UINT64_MAX, 0}) < 0);
    CHECK(db.amount(20) == 700);

    // Reject an unusable template, then fall back to the first eligible one.
    CHECK(call(cost_set, {40, 111, 30}) == 1);
    CHECK(db.at(40).variant->id == 11);
    CHECK(call(cost_set, {5, 222, 0}) == 1);
    CHECK(call(cost_set, {0xFFFFFFFFu, 333, 0}) == 1);
    db.expect({5, 10, 20, 30, 40, 50, 0xFFFFFFFFu});
    refuse_alloc = true;
    CHECK(call(cost_clear, {40}) < 0);
    CHECK(db.amount(40) == 111);
    CHECK(call(cost_set, {45, 123, 0}) < 0);
    CHECK(call(cost_clear, {45}) == 0);
    refuse_alloc = false;
    CHECK(call(cost_clear, {40}) == 1);
    CHECK(call(cost_clear, {40}) == 0);
    CHECK(call(cost_clear, {5}) == 1);
    CHECK(call(cost_clear, {0xFFFFFFFFu}) == 1);
    db.expect({10, 20, 30, 50});

    // A copied price is the template's, with lists of its own and no unlocks.
    uint32_t unlock = 7u;
    first.b.unlocks = &unlock;
    first.b.requirements = first.b.capacity = 1;
    db.records[2].metadata[1] = 30; // the game's records name their item twice
    refuse_alloc = true;
    CHECK(copy_price(60, 30) == -5);
    refuse_alloc = false;
    db.expect({10, 20, 30, 50});
    CHECK(copy_price(60, 30) == 1);
    db.expect({10, 20, 30, 50, 60});
    const Record copy = db.at(60);
    CHECK(copy.tag == 2 && copy.metadata[0] == 3 && copy.metadata[1] == 60);
    CHECK(copy.variant != &first.b && copy.count == 1 && copy.cap == 1);
    CHECK(copy.variant->id == 22 && copy.variant->unlocks == nullptr && copy.variant->requirements == 0);
    CHECK(copy.variant->currency != &first.other && copy.variant->currency->hash == 0xDEAD && db.amount(60) == 20);
    CHECK(db.at(30).variant == &first.b && first.b.requirements == 1 && first.b.currency == &first.other);
    CHECK(copy_price(60, 10) == 1 && db.amount(60) == 20); // keeps the one it has
    CHECK(copy_price(70, 71) == -4);
    // An item's own price only tells whether it has one.
    const auto before_asking = used;
    CHECK(copy_price(30, 30) == 1 && copy_price(71, 71) == -4);
    CHECK(used == before_asking);
    db.expect({10, 20, 30, 50, 60});

    // Several go in with one copy of the table, whatever their order.
    PriceCopy copies[]{{80, 30}, {70, 71}, {60, 30}, {5, 10}, {75, 10}};
    const auto results = [&](std::initializer_list<int32_t> expected) {
        native_store_copy_prices(copies);
        std::size_t i = 0;
        for (int32_t result : expected)
            CHECK(copies[i++].result == result);
    };
    refuse_alloc = true;
    results({-5, -4, 1, -5, -5});
    refuse_alloc = false;
    const auto before_several = used;
    results({1, -4, 1, 1, 1});
    db.expect({5, 10, 20, 30, 50, 60, 75, 80});
    CHECK(used - before_several == 3 * (48 + 16) + 8 * sizeof(Record));
    CHECK(db.amount(80) == 20 && db.amount(5) == 100 && db.amount(75) == 100);
    const auto after_several = used;
    results({1, -4, 1, 1, 1});
    CHECK(used == after_several);
    first.b.unlocks = nullptr;
    first.b.requirements = first.b.capacity = 0;
    db.records[3].metadata[1] = 4; // 5 went in before 30

    // Replace even a non-cash stock record and preserve all of its bytes.
    const Record stock = first.records[1];
    CHECK(call(cost_set, {30, 200, 50}) == 1);
    CHECK(call(cost_set, {30, 201, 0}) == 1);
    CHECK(db.amount(30) == 201 && db.at(30).variant->currency->hash == cash);
    CHECK(first.other.amount == 20);
    CHECK(call(cost_clear, {30}) == 1);
    CHECK(std::memcmp(&stock, &db.at(30), sizeof(stock)) == 0);
    CHECK(std::memcmp(&stock, &first.records[1], sizeof(stock)) == 0);

    // A real store registration keeps its hook and latest fallback price
    // whichever API runs first. Stock still wins over a store price.
    CHECK(call(item_add, {25, 10}) == 1);
    CHECK(call(item_add, {30, 10}) == 1);
    CHECK(call(item_add, {35, 10}) == 1);
    CHECK(call(store_add, {25, 75, 10}) == 1);
    CHECK(call(cost_clear, {25}) == 0);
    CHECK(call(cost_set, {25, 76, 10}) == 1);
    CHECK(call(store_add, {25, 77, 10}) == 1);
    CHECK(db.amount(25) == 76);
    CHECK(call(cost_clear, {25}) == 1);
    CHECK(db.amount(25) == 77);
    CHECK(call(store_add, {30, 88, 10}) == 3);
    CHECK(call(cost_set, {30, 89, 10}) == 1);
    CHECK(call(cost_set, {35, 90, 10}) == 1);
    CHECK(call(store_add, {35, 91, 10}) == 1);
    CHECK(db.amount(35) == 90);
    using Query = uint8_t (*)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    const auto sells = reinterpret_cast<Query>(base + source_rva);
    CHECK(sells(25, 1, 2, 3, 0) == 1);
    CHECK(sells(20, 1, 2, 3, 0) == 0);
    CHECK(call(store_info, {20}) == -1);

    // Same database, new array, different original stock pointers and bytes.
    Stock second;
    second.records[1].tag = 12345;
    second.other.amount = 500;
    db = {{}, second.records, 3, 7};
    ::Sleep(1050u);
    const auto before_keep = used;
    keep_native_store();
    db.expect({10, 20, 25, 30, 35, 50});
    CHECK(used - before_keep == 4 * (48 + 16) + 6 * sizeof(Record)); // one copy of the table
    CHECK(db.amount(20) == 700 && db.at(20).variant != variant);
    CHECK(db.amount(25) == 77 && db.amount(30) == 89 && db.amount(35) == 90);
    CHECK(call(cost_clear, {30}) == 1);
    CHECK(std::memcmp(&db.at(30), &second.records[1], sizeof(Record)) == 0);
    CHECK(call(cost_clear, {35}) == 1);
    CHECK(db.amount(35) == 91);
    CHECK(call(cost_clear, {20}) == 1);
    db.expect({10, 25, 30, 35, 50});

    // Remove all cash templates in a new database. A refused set must never
    // show up later. Clearing before maintenance must not restore stale data.
    CHECK(call(cost_set, {30, 91, 0}) == 1);
    Database next{{}, &second.records[1], 1, 1};
    write(base + slot_rva, &next);
    CHECK(call(cost_clear, {30}) == 1);
    CHECK(next.records == &second.records[1]);
    CHECK(call(cost_set, {15, 99, 0}) < 0);
    CHECK(call(cost_clear, {15}) == 0);
    next = {{}, second.records, 3, 7};
    ::Sleep(1050u);
    keep_native_store();
    next.expect({10, 25, 30, 35, 50});
    CHECK(next.amount(30) == 500);
    CHECK(call(cost_set, {40, 450, 10}) == 1);
    CHECK(call(cost_set, {10, 451, 10}) == 1);
    CHECK(call(cost_set, {50, 452, 10}) == 1);
    // The wheel catalog can take a copy of our array and append a row
    // before clear runs. Teardown unwinds both owners in reverse order.
    const Database store_table = next;
    std::array<Record, 7> wheel{};
    CHECK(next.count == 6);
    std::memcpy(wheel.data(), next.records, next.count * sizeof(Record));
    wheel.back() = second.records[2];
    wheel.back().hash = 60;
    next = {{}, wheel.data(), 7, 7};
    CHECK(call(cost_clear, {40}) == 1);
    next.expect({10, 25, 30, 35, 50, 60});
    CHECK(next.amount(10) == 451 && next.amount(50) == 452);

    // A fault reading the database disables further calls. The shared
    // shutdown journal must still restore the last valid table.
    write(base + slot_rva, base + 0x2000u); // reserved but not committed
    CHECK(call(cost_clear, {10}) == -2);
    write(base + slot_rva, &next);
    CHECK(call(cost_set, {10, 1, 0}) == -1);
    CHECK(copy_price(20, 10) == -2);
    CHECK(next.amount(10) == 451);

    shutdown_native_store();
    shutdown_native_items();
    restore_native_clothing_arrays(false);
    CHECK(next.records == wheel.data() && next.count == 7 && next.cap == 7);
    next = store_table; // wheel catalog shutdown
    restore_native_clothing_arrays();
    CHECK(next.records == second.records && next.count == 3 && next.cap == 7);
    CHECK(next.amount(10) == 100 && next.amount(50) == 100);
    CHECK(base[source_rva] == 0x41);
    CHECK(sells(25, 1, 2, 3, 0) == 0);
    CHECK(call(cost_set, {20, 100, 0}) < 0);
    CHECK(call(cost_clear, {10}) < 0);
}

struct UiLabel {
    uint32_t type;
    uint32_t* texts;
    uint16_t count = 1, cap = 1;
};

struct UiEntry {
    uint32_t key;
    uint32_t item;
    uint32_t padding[2]{};
    UiLabel* labels;
    uint16_t count = 1, cap = 1;
    void* records = nullptr;
    uint16_t record_count = 0, record_cap = 0;
};

static_assert(sizeof(UiLabel) == 0x18 && sizeof(UiEntry) == 0x30 && offsetof(UiEntry, labels) == 0x10);

// An item's description: changed, cleared, and with no room for another text.
void run_descriptions()
{
    constexpr uint32_t label_desc = 0x6BB4C3BCu; // joaat("LABEL_TYPE_DESC")
    auto* base = static_cast<uint8_t*>(::VirtualAlloc(nullptr, image_size, MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    CHECK(base);
    install_allocator(base);
    // The game's text lookup, which knows no text.
    put(base, text_rva, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x45, 0x31, 0xC9, 0x31, 0xF6,
                         0x31, 0xC0, 0x48, 0x83, 0xC4, 0x40, 0x5B, 0x5F, 0x5E, 0xC3});
    NativeRegistry registry;
    install_items(base, registry);
    uint32_t stock_text = 77u;
    UiLabel stock_label{label_desc, &stock_text};
    UiEntry stock{10u, 10u, {}, &stock_label};
    write(base + 0x110u, &stock);
    write(base + 0x118u, uint16_t{1u});
    write(base + 0x11Au, uint16_t{1u});

    const auto describe = [](uint32_t item, const char* words) {
        return native_item_register_labeled(item, 10u, nullptr, 0u, 0u, nullptr, nullptr, words);
    };
    const auto description = [&](uint32_t item) -> uint32_t {
        const auto* entry = *reinterpret_cast<UiEntry* const*>(base + 0x110u);
        for (auto left = *reinterpret_cast<const uint16_t*>(base + 0x118u); left != 0u; --left, ++entry) {
            if (entry->key == item) {
                CHECK(entry->count == 1u && entry->labels->type == label_desc && entry->labels->count == 1u);
                return *entry->labels->texts;
            }
        }
        return 0u;
    };
    using Lookup = const char* (*)(void*, uint32_t, uint8_t);
    const auto shows = [&](uint32_t item, const char* words) {
        const char* text = reinterpret_cast<Lookup>(base + text_rva)(nullptr, description(item), 0u);
        return text && std::strcmp(text, words) == 0;
    };
    const auto set_text = [&](uint32_t hash) {
        NativeCallContext ctx{};
        CHECK(ctx.push_u64(hash) && ctx.push_u64(reinterpret_cast<uintptr_t>("text")));
        CHECK(registry.invoke(text_set, ctx) == VISE_OK);
        return static_cast<int32_t>(ctx.returns[0]) == 1;
    };

    // More changes than there is room for texts.
    char words[32];
    for (int i = 0; i < 600; ++i) {
        std::snprintf(words, sizeof(words), "Description %d", i);
        CHECK(describe(20u, words) == 1);
    }
    CHECK(shows(20u, "Description 599"));
    CHECK(description(10u) == stock_text);

    CHECK(describe(20u, nullptr) == 1);
    CHECK(description(20u) == stock_text);
    CHECK(describe(20u, "Back again") == 1);
    CHECK(shows(20u, "Back again"));

    uint32_t texts = 0u;
    while (texts < 600u && set_text(1000u + texts))
        ++texts;
    CHECK(texts > 0u && texts < 600u);
    CHECK(describe(30u, "No room") == -4);
    CHECK(describe(20u, "Still changes") == 1);
    CHECK(shows(20u, "Still changes"));

    shutdown_native_items();
    restore_native_clothing_arrays();
    CHECK(*reinterpret_cast<UiEntry* const*>(base + 0x110u) == &stock);
}

} // namespace

int main(int argc, char** argv)
{
    if (argc > 1 && std::strcmp(argv[1], "descriptions") == 0)
        run_descriptions();
    else
        run(argc > 1);
    std::puts("native store tests passed");
    return 0;
}
#else
int main()
{
    std::puts("native store tests skipped (MSVC x64 only)");
    return 0;
}
#endif
