// Adding a Full Kit to a made-up item database laid out like the game's.
#include <vise/vehicle_kits.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace vise::core;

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

constexpr uint32_t emerus = 0xFC517ACCu;
constexpr uint32_t hypercar_shop = 2u;

template <typename T>
T rd(const uint8_t* p)
{
    T value{};
    std::memcpy(&value, p, sizeof(T));
    return value;
}

template <typename T>
void wr(uint8_t* p, T value)
{
    std::memcpy(p, &value, sizeof(T));
}

struct Game {
    std::vector<uint8_t> memory;
    std::size_t used = 64u;
    bool kits_in_reach = true;
    int arrays_left = 1000;
    VehicleKitTables tables;

    Game() : memory(1u << 20u, 0u) { tables.database = memory.data(); }

    uint8_t* room(std::size_t size)
    {
        uint8_t* block = memory.data() + used;
        used += (size + 15u) & ~std::size_t{15u};
        return block;
    }

    uint8_t* hashes(const std::vector<uint32_t>& values)
    {
        uint8_t* list = room(values.size() * 4u + 4u);
        if (!values.empty())
            std::memcpy(list, values.data(), values.size() * 4u);
        return list;
    }

    // `components`: their types; 0x1B holds `parts`.
    uint8_t* item(uint32_t key, uint32_t slot, uint32_t purchase, uint64_t shops,
                  const std::vector<uint32_t>& components, const std::vector<uint32_t>& parts)
    {
        uint8_t* entry = room(0x80u);
        uint8_t* record = room(0x48u);
        wr(entry, uint64_t{0x7FFC5CE92310u});
        wr(entry + 0x10u, record);
        entry[0x19u] = 1u;
        wr(entry + 0x20u, key);
        wr(record + 0x08u, key);
        wr(record + 0x0Cu, slot);
        wr(record + 0x10u, purchase);
        std::memcpy(record + 0x40u, &shops, 6u);
        uint8_t* list = room(components.size() * 8u + 8u);
        for (std::size_t i = 0u; i < components.size(); ++i) {
            uint8_t* component = room(0x40u);
            uint8_t* object = room(0x20u);
            wr(component + 0x10u, object);
            wr(object, uint64_t{0x7FFC5CE97AC0u});
            if (components[i] == 0x1Bu) {
                wr(object + 0x10u, static_cast<uint32_t>(parts.size()));
                wr(object + 0x14u, static_cast<uint32_t>(parts.size()));
                wr(object + 0x18u, hashes(parts));
            }
            wr(list + i * 8u, component);
        }
        wr(entry + 0x28u, static_cast<uint32_t>(components.size()));
        wr(entry + 0x2Cu, static_cast<uint32_t>(components.size()));
        wr(entry + 0x30u, list);
        wr(entry + 0x50u, hashes(components));
        return entry;
    }

    uint8_t* vehicle(uint32_t key, const std::vector<uint8_t*>& items)
    {
        uint8_t* entry = item(key, 0u, 0u, 0u, {}, {});
        uint8_t* list = room(items.size() * 8u + 8u);
        for (std::size_t i = 0u; i < items.size(); ++i)
            wr(list + i * 8u, items[i]);
        wr(entry + 0x68u, static_cast<uint32_t>(items.size()));
        wr(entry + 0x6Cu, static_cast<uint32_t>(items.size()));
        wr(entry + 0x70u, list);
        return entry;
    }

    // Room for two more, as the game leaves some.
    uint8_t* catalog(std::vector<uint8_t*> entries)
    {
        std::sort(entries.begin(), entries.end(), [](const uint8_t* a, const uint8_t* b) {
            return rd<uint32_t>(a + 0x20u) < rd<uint32_t>(b + 0x20u);
        });
        uint8_t* header = room(0x30u);
        uint8_t* offsets = room(entries.size() * 4u + 8u);
        for (std::size_t i = 0u; i < entries.size(); ++i)
            wr(offsets + i * 4u, static_cast<uint32_t>(entries[i] - memory.data()));
        wr(header + 0x10u, static_cast<uint32_t>(entries.size() + 2u));
        wr(header + 0x14u, static_cast<uint32_t>(entries.size()));
        wr(header + 0x18u, offsets);
        header[0x20u] = 1u;
        header[0x22u] = 1u;
        return header;
    }

    VehicleKitMemory allocators()
    {
        VehicleKitMemory allocators;
        allocators.arrays = [](void* user, std::size_t size) noexcept -> void* {
            auto& game = *static_cast<Game*>(user);
            return game.arrays_left-- > 0 ? game.room(size) : nullptr;
        };
        allocators.kits = [](void* user, std::size_t size) noexcept -> void* {
            auto& game = *static_cast<Game*>(user);
            return game.kits_in_reach ? game.room(size) : nullptr;
        };
        allocators.user = this;
        return allocators;
    }

    VehicleKitStatus put(const VehicleKit& kit) { return put_vehicle_kit(tables, allocators(), kit); }

    // As the game's lookup (0x04AAC2E8): a binary search.
    uint8_t* find(const uint8_t* catalog, uint32_t key) const
    {
        const auto* offsets = rd<uint8_t*>(catalog + 0x18u);
        int64_t low = 0;
        int64_t high = static_cast<int64_t>(rd<uint32_t>(catalog + 0x14u)) - 1;
        while (low <= high) {
            const int64_t middle = (low + high) / 2;
            uint8_t* entry = tables.database + rd<uint32_t>(offsets + middle * 4);
            const auto found = rd<uint32_t>(entry + 0x20u);
            if (found == key)
                return entry[0x19u] == 1u ? entry : nullptr;
            if (found < key)
                low = middle + 1;
            else
                high = middle - 1;
        }
        return nullptr;
    }

    // As _GET_VEHICLE_CHILD_MOD_ITEMS (0x04AAC270).
    std::vector<uint32_t> parts_of(uint32_t key) const
    {
        const uint8_t* entry = find(tables.items, key);
        if (!entry)
            return {};
        const auto* types = rd<uint8_t*>(entry + 0x50u) + entry[0x71u] * 4u;
        const auto* components = rd<uint8_t*>(entry + 0x30u) + entry[0x70u] * 8u;
        for (uint32_t i = 0u; i < rd<uint32_t>(entry + 0x2Cu) - entry[0x70u]; ++i) {
            if (rd<uint32_t>(types + i * 4u) != 0x1Bu)
                continue;
            const auto* object = rd<uint8_t*>(rd<uint8_t*>(components + i * 8u) + 0x10u);
            std::vector<uint32_t> parts(rd<uint32_t>(object + 0x14u));
            std::memcpy(parts.data(), rd<uint8_t*>(object + 0x18u), parts.size() * 4u);
            return parts;
        }
        return {};
    }

    // As _GET_MOD_ITEMS_FOR_SLOT's last walk (0x032ED25B).
    std::vector<uint32_t> kits_at(uint32_t vehicle_key, uint32_t shop) const
    {
        const uint8_t* vehicle = find(tables.vehicles, vehicle_key);
        std::vector<uint32_t> keys;
        for (uint32_t i = 0u; i < rd<uint32_t>(vehicle + 0x6Cu); ++i) {
            const auto* entry = rd<uint8_t*>(rd<uint8_t*>(vehicle + 0x70u) + i * 8u);
            const auto* record = rd<uint8_t*>(entry + 0x10u);
            if (rd<uint32_t>(record + 0x0Cu) == kVehicleKitSlot && (record[0x40u + shop / 8u] >> (shop % 8u) & 1u))
                keys.push_back(rd<uint32_t>(entry + 0x20u));
        }
        return keys;
    }
};

const std::vector<uint32_t> stock_parts{0x6E124E50u, 0xFB574F51u};

// An Emerus with a paint, a kit of another shop, two kits a template can't be
// taken from, and one it can.
Game sample()
{
    Game game;
    uint8_t* paint = game.item(0x10u, 0x9999u, 0xA0u, 1u << hypercar_shop, {0x03u}, {});
    uint8_t* other_shop = game.item(0x20u, kVehicleKitSlot, 0xA1u, 1u << 7u, {0x1Bu}, stock_parts);
    uint8_t* more_components = game.item(0x30u, kVehicleKitSlot, 0xA2u, 1u << hypercar_shop, {0x0Bu, 0x1Bu}, stock_parts);
    uint8_t* unsold = game.item(0x40u, kVehicleKitSlot, 0u, 1u << hypercar_shop, {0x1Bu}, stock_parts);
    uint8_t* stock = game.item(0x50u, kVehicleKitSlot, 0xE3499F3Eu, 1u << hypercar_shop | uint64_t{1u} << 41u, {0x1Bu}, stock_parts);
    game.tables.items = game.catalog({paint, other_shop, more_components, unsold, stock});
    game.tables.vehicles = game.catalog(
        {game.vehicle(emerus, {paint, other_shop, more_components, unsold, stock}), game.vehicle(0x99u, {paint})});
    return game;
}

VehicleKit black_widow()
{
    VehicleKit kit;
    kit.key = 0x35u;
    kit.vehicle = emerus;
    kit.shops = {hypercar_shop};
    kit.purchase = 0xBEEFu;
    for (uint32_t i = 0u; i < 123u; ++i)
        kit.parts.push_back(0x1000u + i);
    return kit;
}

void a_kit_is_listed_found_and_sold_as_its_own()
{
    Game game = sample();
    const VehicleKit kit = black_widow();
    uint32_t purchase = 0u;
    CHECK(vehicle_kit_template(game.tables, kit, purchase) == VehicleKitStatus::ok);
    CHECK(purchase == 0xE3499F3Eu);
    CHECK(!vehicle_kit_item_exists(game.tables, kit.key));
    const std::vector<uint8_t> before(game.memory.begin(), game.memory.begin() + static_cast<std::ptrdiff_t>(game.used));

    CHECK(game.put(kit) == VehicleKitStatus::ok);
    CHECK(vehicle_kit_item_exists(game.tables, kit.key));
    CHECK((game.kits_at(emerus, hypercar_shop) == std::vector<uint32_t>{0x30u, 0x40u, 0x50u, kit.key}));
    CHECK(game.kits_at(emerus, 41u) == std::vector<uint32_t>{0x50u}); // not at the template's other shop
    CHECK(game.kits_at(emerus, 7u) == std::vector<uint32_t>{0x20u});
    CHECK(game.kits_at(0x99u, hypercar_shop).empty());
    CHECK(game.parts_of(kit.key) == kit.parts);
    CHECK(game.parts_of(0x50u) == stock_parts);
    const uint8_t* record = rd<uint8_t*>(game.find(game.tables.items, kit.key) + 0x10u);
    CHECK(rd<uint32_t>(record + 0x08u) == kit.key && rd<uint32_t>(record + 0x10u) == kit.purchase);
    for (const uint32_t key : {0x10u, 0x20u, 0x30u, 0x40u, 0x50u})
        CHECK(game.find(game.tables.items, key) != nullptr);

    // Of all that was there, only the two headers changed.
    std::size_t changed = 0u;
    const auto* items = game.tables.items + 0x10u;
    const auto* list = game.find(game.tables.vehicles, emerus) + 0x68u;
    for (std::size_t i = 0u; i < before.size(); ++i) {
        const uint8_t* at = game.memory.data() + i;
        const bool header = (at >= items && at < items + 16u) || (at >= list && at < list + 16u);
        changed += *at != before[i] && !header;
    }
    CHECK(changed == 0u);
}

void only_a_kit_of_parts_alone_is_copied()
{
    // Each of these would leave the copy with something the kit isn't.
    Game game;
    uint8_t* after = game.item(0x30u, kVehicleKitSlot, 0xA2u, 1u << hypercar_shop, {0x1Bu, 0x0Bu}, stock_parts);
    uint8_t* before = game.item(0x31u, kVehicleKitSlot, 0xA3u, 1u << hypercar_shop, {0x0Bu, 0x1Bu}, stock_parts);
    uint8_t* other = game.item(0x32u, kVehicleKitSlot, 0xA4u, 1u << hypercar_shop, {0x0Bu}, {});
    uint8_t* none = game.item(0x33u, kVehicleKitSlot, 0xA5u, 1u << hypercar_shop, {}, {});
    game.tables.items = game.catalog({after, before, other, none});
    game.tables.vehicles = game.catalog({game.vehicle(emerus, {after, before, other, none})});
    uint32_t purchase = 0u;
    CHECK(vehicle_kit_template(game.tables, black_widow(), purchase) == VehicleKitStatus::no_template);
    CHECK(game.put(black_widow()) == VehicleKitStatus::no_template);
}

void putting_it_again_adds_only_what_is_missing()
{
    Game game = sample();
    const VehicleKit kit = black_widow();
    CHECK(game.put(kit) == VehicleKitStatus::ok);
    const std::size_t used = game.used;
    CHECK(game.put(kit) == VehicleKitStatus::ok);
    CHECK(game.used == used);

    // The game built the vehicle's list again.
    uint8_t* vehicle = game.find(game.tables.vehicles, emerus);
    wr(vehicle + 0x6Cu, rd<uint32_t>(vehicle + 0x6Cu) - 1u);
    CHECK(game.kits_at(emerus, hypercar_shop).size() == 3u);
    CHECK(game.put(kit) == VehicleKitStatus::ok);
    CHECK(game.kits_at(emerus, hypercar_shop).size() == 4u);
    CHECK(rd<uint32_t>(game.tables.items + 0x14u) == 6u);

    VehicleKit second = black_widow();
    second.key = 0xFFFFFFF0u; // after every other
    second.purchase = 0xBEE5u;
    second.parts = {0x77u};
    CHECK(game.put(second) == VehicleKitStatus::ok);
    CHECK(game.kits_at(emerus, hypercar_shop).size() == 5u);
    CHECK(game.parts_of(second.key) == second.parts && game.parts_of(kit.key) == kit.parts);
}

void several_go_in_with_one_copy_of_the_catalog()
{
    Game game = sample();
    std::vector<VehicleKit> kits(6u, black_widow());
    const uint32_t keys[]{0x05u, 0x35u, 0x36u, 0x38u, 0x50u, 0xFFFFFFF0u}; // before, among and after the others
    for (std::size_t i = 0u; i < kits.size(); ++i) {
        kits[i].key = keys[i];
        kits[i].purchase = 0xBE00u + static_cast<uint32_t>(i);
        kits[i].parts = {0x1000u + static_cast<uint32_t>(i)};
    }
    CHECK(game.put(kits[1]) == VehicleKitStatus::ok);
    kits[1].parts = {0x77u};   // is there, with other parts
    kits[3].vehicle = 0x1234u; // no such vehicle, and 0x50 is the stock kit's
    std::vector<VehicleKitPut> puts;
    for (const VehicleKit& kit : kits)
        puts.push_back({&kit});
    const auto put = [&](VehicleKitStatus missing) {
        put_vehicle_kits(game.tables, game.allocators(), puts);
        CHECK(puts[1].status == VehicleKitStatus::ok);
        CHECK(puts[3].status == VehicleKitStatus::no_vehicle && puts[4].status == VehicleKitStatus::taken);
        for (const std::size_t i : {0u, 2u, 5u})
            CHECK(puts[i].status == missing);
    };

    // No memory for the catalog's copy: only the kit that was there changes.
    game.arrays_left = 0;
    put(VehicleKitStatus::no_memory);
    CHECK(rd<uint32_t>(game.tables.items + 0x14u) == 6u);
    CHECK(game.parts_of(0x35u) == kits[1].parts);
    CHECK((game.kits_at(emerus, hypercar_shop) == std::vector<uint32_t>{0x30u, 0x40u, 0x50u, 0x35u}));

    game.arrays_left = 1000;
    put(VehicleKitStatus::ok);
    CHECK(game.arrays_left == 1000 - 1 - 3); // the catalog's, and the vehicle's list for each
    CHECK(rd<uint32_t>(game.tables.items + 0x14u) == 9u);
    CHECK((game.kits_at(emerus, hypercar_shop) ==
           std::vector<uint32_t>{0x30u, 0x40u, 0x50u, 0x35u, 0x05u, 0x36u, 0xFFFFFFF0u}));
    for (const std::size_t i : {0u, 1u, 2u, 5u})
        CHECK(game.parts_of(kits[i].key) == kits[i].parts);
    for (const uint32_t key : {0x10u, 0x20u, 0x30u, 0x40u, 0x50u})
        CHECK(game.find(game.tables.items, key) != nullptr);

    const std::size_t used = game.used;
    put(VehicleKitStatus::ok);
    CHECK(game.used == used);
    game.tables.items = nullptr;
    put_vehicle_kits(game.tables, game.allocators(), puts);
    CHECK(puts[0].status == VehicleKitStatus::not_ready && puts[3].status == VehicleKitStatus::not_ready);
}

void putting_it_with_other_parts_changes_only_those()
{
    Game game = sample();
    VehicleKit kit = black_widow();
    VehicleKit second = black_widow();
    second.key = 0x34u;
    second.purchase = 0xBEE5u;
    CHECK(game.put(kit) == VehicleKitStatus::ok && game.put(second) == VehicleKitStatus::ok);
    const auto listed = game.kits_at(emerus, hypercar_shop);

    // Fewer, as many but not the same, and more.
    for (const std::size_t count : {std::size_t{114u}, std::size_t{114u}, std::size_t{200u}}) {
        const std::vector<uint32_t> before = kit.parts;
        kit.parts.resize(count, 0x2000u);
        kit.parts.back() += 1u;
        CHECK(game.put(kit) == VehicleKitStatus::ok);
        CHECK(game.parts_of(kit.key) == kit.parts && kit.parts != before);
        CHECK(game.kits_at(emerus, hypercar_shop) == listed);
        CHECK(rd<uint32_t>(game.tables.items + 0x14u) == 7u);
        // The vehicle lists the item the catalog has, not the one before.
        const uint8_t* vehicle = game.find(game.tables.vehicles, emerus);
        CHECK(rd<uint8_t*>(rd<uint8_t*>(vehicle + 0x70u) + 5u * 8u) == game.find(game.tables.items, kit.key));
        const std::size_t used = game.used;
        CHECK(game.put(kit) == VehicleKitStatus::ok);
        CHECK(game.used == used);
    }
    CHECK(game.parts_of(second.key) == second.parts && game.parts_of(0x50u) == stock_parts);

    // No memory for the new parts: the kit keeps those it had.
    const std::vector<uint32_t> before = kit.parts;
    kit.parts = {0x77u};
    game.kits_in_reach = false;
    CHECK(game.put(kit) == VehicleKitStatus::no_memory);
    CHECK(game.parts_of(kit.key) == before && game.kits_at(emerus, hypercar_shop) == listed);

    // The vehicle's list lost the kit as its parts changed.
    game.kits_in_reach = true;
    uint8_t* vehicle = game.find(game.tables.vehicles, emerus);
    wr(vehicle + 0x6Cu, 5u);
    CHECK(game.put(kit) == VehicleKitStatus::ok && game.put(second) == VehicleKitStatus::ok);
    CHECK(game.parts_of(kit.key) == kit.parts && game.kits_at(emerus, hypercar_shop) == listed);
    remove_vehicle_kit(game.tables, kit);
    CHECK(game.kits_at(emerus, hypercar_shop).size() == listed.size() - 1u);
}

void a_kit_can_be_at_several_shops()
{
    constexpr uint32_t other_shop = 7u;
    Game game = sample();
    VehicleKit kit = black_widow();
    kit.shops = {other_shop, hypercar_shop, other_shop};
    uint32_t purchase = 0u;
    CHECK(vehicle_kit_template(game.tables, kit, purchase) == VehicleKitStatus::ok);
    CHECK(purchase == 0xA1u); // the first shop's
    kit.shops = {hypercar_shop, other_shop};
    CHECK(vehicle_kit_template(game.tables, kit, purchase) == VehicleKitStatus::ok);
    CHECK(purchase == 0xE3499F3Eu);

    CHECK(game.put(kit) == VehicleKitStatus::ok);
    CHECK((game.kits_at(emerus, hypercar_shop) == std::vector<uint32_t>{0x30u, 0x40u, 0x50u, kit.key}));
    CHECK((game.kits_at(emerus, other_shop) == std::vector<uint32_t>{0x20u, kit.key}));
    CHECK(game.kits_at(emerus, 41u) == std::vector<uint32_t>{0x50u});
    const std::size_t used = game.used;
    CHECK(game.put(kit) == VehicleKitStatus::ok);
    CHECK(game.used == used);

    // Taken off one of them, and put back: it is still one item in one place.
    kit.shops = {hypercar_shop};
    CHECK(game.put(kit) == VehicleKitStatus::ok);
    CHECK(game.kits_at(emerus, other_shop) == std::vector<uint32_t>{0x20u});
    CHECK((game.kits_at(emerus, hypercar_shop) == std::vector<uint32_t>{0x30u, 0x40u, 0x50u, kit.key}));
    kit.shops = {hypercar_shop, 41u};
    CHECK(game.put(kit) == VehicleKitStatus::ok);
    CHECK((game.kits_at(emerus, 41u) == std::vector<uint32_t>{0x50u, kit.key}));
    CHECK(rd<uint32_t>(game.tables.items + 0x14u) == 6u);
    CHECK(game.parts_of(kit.key) == kit.parts);
}

void what_an_item_is_sold_as()
{
    Game game = sample();
    CHECK(vehicle_kit_item_purchase(game.tables, 0x10u) == 0xA0u);
    CHECK(vehicle_kit_item_purchase(game.tables, 0x40u) == 0u); // not sold
    CHECK(vehicle_kit_item_purchase(game.tables, 0x35u) == 0u); // no such item
    CHECK(game.put(black_widow()) == VehicleKitStatus::ok);
    CHECK(vehicle_kit_item_purchase(game.tables, 0x35u) == 0xBEEFu);
    game.tables.items = nullptr;
    CHECK(vehicle_kit_item_purchase(game.tables, 0x10u) == 0u);
}

void parts_that_can_not_be_in_a_kit_are_left_out()
{
    Game game = sample();
    VehicleKit kit = black_widow();
    CHECK(game.put(kit) == VehicleKitStatus::ok);
    // Added again with itself among its parts, which exists by now.
    kit.parts = {0x10u, kit.key, 0x7777u, 0x50u};
    std::vector<uint32_t> left_out;
    const std::vector<uint32_t> kits{kit.key};
    check_vehicle_kit_parts(game.tables, kit, kits, left_out);
    CHECK((kit.parts == std::vector<uint32_t>{0x10u, 0x50u}));
    CHECK((left_out == std::vector<uint32_t>{kit.key, 0x7777u}));
    kit.parts = {kit.key};
    check_vehicle_kit_parts(game.tables, kit, kits, left_out);
    CHECK(kit.parts.empty());
}

void removing_it_leaves_the_games_own()
{
    Game game = sample();
    const VehicleKit kit = black_widow();
    remove_vehicle_kit(game.tables, kit); // nothing to do
    CHECK(game.put(kit) == VehicleKitStatus::ok);
    remove_vehicle_kit(game.tables, kit);
    CHECK(!vehicle_kit_item_exists(game.tables, kit.key));
    CHECK((game.kits_at(emerus, hypercar_shop) == std::vector<uint32_t>{0x30u, 0x40u, 0x50u}));
    for (const uint32_t key : {0x10u, 0x20u, 0x30u, 0x40u, 0x50u})
        CHECK(game.find(game.tables.items, key) != nullptr);
    CHECK(game.put(kit) == VehicleKitStatus::ok);
    CHECK(game.parts_of(kit.key) == kit.parts);

    // Nor an item that is another's by now.
    VehicleKit other = kit;
    other.purchase = 0xBEE5u;
    remove_vehicle_kit(game.tables, other);
    CHECK(vehicle_kit_item_exists(game.tables, kit.key));
}

void a_moved_kit_is_only_at_its_new_place()
{
    constexpr uint32_t other_car = 0x99u;
    Game game = sample();
    uint8_t* const stock = game.find(game.tables.items, 0x50u);
    uint8_t* const paint = game.find(game.tables.items, 0x10u);
    game.tables.vehicles = game.catalog({game.vehicle(emerus, {paint, game.find(game.tables.items, 0x20u), stock}),
                                         game.vehicle(other_car, {stock, paint})});
    const auto keys_of = [&](uint32_t vehicle_key) {
        const uint8_t* vehicle = game.find(game.tables.vehicles, vehicle_key);
        std::vector<uint32_t> keys;
        for (uint32_t i = 0u; i < rd<uint32_t>(vehicle + 0x6Cu); ++i) {
            const auto* item = rd<uint8_t*>(rd<uint8_t*>(vehicle + 0x70u) + i * 8u);
            keys.push_back(rd<uint32_t>(item + 0x20u));
            CHECK(item == game.find(game.tables.items, keys.back())); // the catalog's, not one before it
        }
        return keys;
    };
    const auto move = [&](const VehicleKit& from, const VehicleKit& to) {
        VehicleKitPut put{&to, &from};
        put_vehicle_kits(game.tables, game.allocators(), {&put, 1u});
        return put.status;
    };
    const std::vector<uint32_t> without{0x10u, 0x20u, 0x50u};
    const std::vector<uint32_t> with{0x10u, 0x20u, 0x50u, 0x35u};

    const VehicleKit kit = black_widow();
    CHECK(game.put(kit) == VehicleKitStatus::ok);

    // To another shop: nothing but the item changes.
    VehicleKit shop = kit;
    shop.shops = {7u};
    shop.purchase = 0xBEE5u;
    CHECK(game.put(shop) == VehicleKitStatus::taken); // it has to be told where from
    game.arrays_left = 0;
    CHECK(move(kit, shop) == VehicleKitStatus::ok);
    CHECK(keys_of(emerus) == with);
    CHECK((game.kits_at(emerus, hypercar_shop) == std::vector<uint32_t>{0x50u}));
    CHECK((game.kits_at(emerus, 7u) == std::vector<uint32_t>{0x20u, kit.key}));
    CHECK(vehicle_kit_item_purchase(game.tables, kit.key) == shop.purchase);

    // To another vehicle, first with no memory for its list, or for the item.
    VehicleKit car = kit;
    car.vehicle = other_car;
    car.purchase = 0xBEE6u;
    const auto stays = [&](int line) {
        check(move(shop, car) == VehicleKitStatus::no_memory, "no memory", line);
        check(keys_of(emerus) == with, "still where it was", line);
        check(keys_of(other_car) == std::vector<uint32_t>{0x50u, 0x10u}, "not at the new one", line);
        check(vehicle_kit_item_purchase(game.tables, kit.key) == shop.purchase, "sold as before", line);
    };
    stays(__LINE__);
    game.arrays_left = 1;
    game.kits_in_reach = false;
    stays(__LINE__);
    game.kits_in_reach = true;
    CHECK(move(shop, car) == VehicleKitStatus::ok);
    CHECK(keys_of(emerus) == without);
    CHECK((keys_of(other_car) == std::vector<uint32_t>{0x50u, 0x10u, kit.key}));
    CHECK(vehicle_kit_item_purchase(game.tables, kit.key) == car.purchase);
    CHECK(game.parts_of(kit.key) == kit.parts);
    CHECK(rd<uint32_t>(game.tables.items + 0x14u) == 6u);
}

void what_can_not_be_added_changes_nothing_listed()
{
    const VehicleKit good = black_widow();
    const auto refused = [&](Game& game, const VehicleKit& kit, VehicleKitStatus why, int line) {
        check(game.put(kit) == why, "refused for the reason given", line);
        check(game.kits_at(emerus, hypercar_shop).size() == 3u, "nothing listed", line);
    };
    {
        Game game = sample();
        VehicleKit kit = good;
        kit.vehicle = 0x1234u;
        refused(game, kit, VehicleKitStatus::no_vehicle, __LINE__);
        kit = good;
        kit.shops = {9u};
        refused(game, kit, VehicleKitStatus::no_template, __LINE__);
        kit.shops = {hypercar_shop, 9u}; // one of them has none
        refused(game, kit, VehicleKitStatus::no_template, __LINE__);
        kit = good;
        kit.parts.clear();
        refused(game, kit, VehicleKitStatus::no_parts, __LINE__);
        kit = good;
        kit.key = 0x50u; // the stock kit's
        refused(game, kit, VehicleKitStatus::taken, __LINE__);
    }
    {
        Game game = sample();
        game.kits_in_reach = false;
        refused(game, good, VehicleKitStatus::no_memory, __LINE__);
        CHECK(!vehicle_kit_item_exists(game.tables, good.key));
    }
    {
        // Memory out of the offsets' reach.
        Game game = sample();
        VehicleKitMemory memory = game.allocators();
        memory.kits = [](void* user, std::size_t) noexcept -> void* {
            auto& g = *static_cast<Game*>(user);
            return reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(g.memory.data()) - 0x1000u);
        };
        CHECK(put_vehicle_kit(game.tables, memory, good) == VehicleKitStatus::no_memory);
        CHECK(!vehicle_kit_item_exists(game.tables, good.key));
    }
    {
        // Memory for the catalog but not for the vehicle's list: in neither.
        Game game = sample();
        game.arrays_left = 1;
        refused(game, good, VehicleKitStatus::no_memory, __LINE__);
        CHECK(!vehicle_kit_item_exists(game.tables, good.key));
        for (const uint32_t key : {0x10u, 0x20u, 0x30u, 0x40u, 0x50u})
            CHECK(game.find(game.tables.items, key) != nullptr);
        game.arrays_left = 10;
        CHECK(game.put(good) == VehicleKitStatus::ok);
        CHECK(rd<uint32_t>(game.tables.items + 0x14u) == 6u);
    }
    for (const std::size_t field : {std::size_t{0x20u}, std::size_t{0x21u}, std::size_t{0x14u}}) {
        // Not sorted, waiting to be sorted, or empty.
        Game game = sample();
        game.tables.items[field] = field == 0x21u ? 1u : 0u;
        CHECK(game.put(good) == VehicleKitStatus::not_ready);
    }
    {
        Game game = sample();
        game.tables.vehicles = nullptr;
        CHECK(game.put(good) == VehicleKitStatus::not_ready);
        uint32_t purchase = 0u;
        CHECK(vehicle_kit_template(game.tables, good, purchase) == VehicleKitStatus::not_ready);
        remove_vehicle_kit(game.tables, good);
    }
}

void a_visit_to_a_shop_is_an_event_a_second_at_most()
{
    const uint8_t hypercars[6] = {0x04u, 0u, 0u, 0u, 0u, 0u};
    const uint8_t two_types[6] = {0x01u, 0u, 0u, 0u, 0u, 0x80u};
    const uint8_t no_shop[6] = {};

    VehicleShopVisits visits;
    CHECK(visits.take(5000u).empty());
    visits.note(emerus, no_shop);
    visits.note(0u, hypercars);
    CHECK(visits.take(5000u).empty());

    // A shop asks for a list for each slot: one event.
    for (int i = 0; i < 88; ++i)
        visits.note(emerus, hypercars);
    CHECK(visits.take(5000u) == "{\"vehicle\":4233198284,\"shop_types\":[2]}");
    CHECK(visits.take(9000u).empty());

    // Those asked for too soon after it wait, and the latest counts.
    visits.note(emerus, hypercars);
    CHECK(!visits.take(9000u).empty());
    visits.note(emerus, hypercars);
    visits.note(1u, two_types);
    CHECK(visits.take(9999u).empty());
    CHECK(visits.take(10000u) == "{\"vehicle\":1,\"shop_types\":[0,47]}");

    // Those asked for while nobody wants the event are not sent later.
    visits.note(emerus, hypercars);
    CHECK(visits.take(20000u, false).empty());
    CHECK(visits.take(20001u, true).empty());
    visits.note(emerus, hypercars);
    CHECK(!visits.take(20002u, true).empty());
}

} // namespace

int main()
{
    a_kit_is_listed_found_and_sold_as_its_own();
    only_a_kit_of_parts_alone_is_copied();
    putting_it_again_adds_only_what_is_missing();
    several_go_in_with_one_copy_of_the_catalog();
    putting_it_with_other_parts_changes_only_those();
    a_kit_can_be_at_several_shops();
    what_an_item_is_sold_as();
    parts_that_can_not_be_in_a_kit_are_left_out();
    removing_it_leaves_the_games_own();
    a_moved_kit_is_only_at_its_new_place();
    what_can_not_be_added_changes_nothing_listed();
    a_visit_to_a_shop_is_an_event_a_second_at_most();
    if (g_failures == 0)
        std::puts("vehicle kits: ok");
    return g_failures == 0 ? 0 : 1;
}
