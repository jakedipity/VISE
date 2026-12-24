# Vehicle kits

`VISE::_VEHICLE_KIT_ADD` (`0x56495345564B4144`) adds a new Full Kit to the game's vehicle mod shops. Stock kits and items are not changed.

```lua
local KIT = vise.joaat("my_mod_red_emerus") -- any name that no other item has
local SHOPS = { 2, 10 } -- shop types: Luxury and Tuner
local PARTS = { -- mod item hashes
    -- the wheels
    0x143472DB, 0xC58A5A90, 0xE00AA295, 0xA6231A8B, 0xD9D34D60, 0xC0A52072, 0x22F132A8,
    -- the paints: type, colour, specular
    0x4222A189, 0x3FEFF3E4, 0x81B0A905,
    0x6706BD26, 0x3B9EEA1D, 0x6F8448C8,
    0x7A8F0A6E, 0xFB63DEDA, 0x8441DFB6,
    -- resprays: mirrors, spoiler, roof and two more
    0xFA62E35F, 0x2128BE35, 0x8B1EA617, 0x319BFE19, 0x5395730E,
}

local function u32_array(values)
    local array = buffer.create(#values * 4)
    for i, value in values do
        buffer.writeu32(array, (i - 1) * 4, value)
    end
    return array
end

local wait, done = 0, false
vise.on_tick(function(dt)
    wait -= dt
    if done or wait > 0 then
        return
    end
    wait = 2
    local result = vise.native.call("VISE::_VEHICLE_KIT_ADD", "u32,str,buf,u32,str,str,buf,u32->i32",
                                    KIT, "emerus", u32_array(SHOPS), #SHOPS,
                                    "Red Emerus", "Red from nose to tail.",
                                    u32_array(PARTS), #PARTS)
    done = result ~= -1 -- -1: still loading, try again
    if done then
        vise.log("Red Emerus: " .. result)
    end
end)
```

- `kit`: the kit's item hash, the mod's choice.
- `model`: the vehicle's model name.
- `shop types`, `count`: which shops sell it, 1 to 48 types from 0 to 47, as in the filter of `VEHICLE::_GET_MOD_ITEMS_FOR_SLOT`; the known ones are below. Each must sell a Full Kit of the game's own for the vehicle: the new one is a copy of the first shop's.
- `name`: what the shop calls it, 1 to 255 bytes.
- `description`: the text the shop shows with it, up to 255 bytes. Empty: that of the kit it is a copy of.
- `parts`, `count`: 1 to 256 mod item hashes. Ones the game doesn't have, and kits added with this native, are left out and logged.

| Shop type | |
| :--- | :--- |
| `2` | Luxury |
| `3` | Hot Rod |
| `4` | Lowrider |
| `5` | Muscle |
| `6` | Off-Road |
| `10` | Tuner |
| `12` | Chopper |
| `13` | Dirt Bike |
| `14` | Sports Bike |

It returns `1` when the kit is on sale, or why it is not:

| | |
| :--- | :--- |
| `-1` | the game's tables are not loaded yet; try again later |
| `-2` | no such vehicle |
| `-3` | one of the shops sells no Full Kit for the vehicle |
| `-4` | none of the parts can be used |
| `-5` | no memory |
| `-6` | the hash is that of one of the game's own items |
| `-7`, `-8` | its item or its price could not be added |
| `-9` | reading or changing the tables faulted; kits are off until the game restarts |

A count, shop type or text out of range is an error.

## Good to know

- Adding a kit again replaces it, so a mod can be reloaded. Two mods must not use the same hash: the last one to add it wins.
- A kit stays until the game restarts. Each takes one of the 256 items that all mods can add together, and another if its vehicle or first shop type changes. A mod with many kits should add a vehicle's once it gets to a shop: VISE sends the event `vise:vehicle_shop` then (see [abi.md](abi.md)).
- The shop calls a kit sold out while any of its parts is locked, as it does with the game's own.
- The price is that of the parts the car doesn't have yet, plus the fee of the kit it was copied from, $25 for nearly all.
- The shop shows a kit as applied only while the car has every one of its parts. The game resets some slots itself when the car leaves the shop, so leave parts for these out: `0x75939B79`, `0xFDE34AD2`, `0x2A69584D`, `0x542B6530`, `0x369585AA`, `0x2C29EA96`, `0x082BEB2B`, `0x18824E6B`.
- Buying a kit takes the wheels and some other parts off the car, then adds the kit's own. So list wheels in every kit. To look the same over any other kit, it has to list the whole look, stock parts included.

What was seen in game is in [player-swap-and-mods](re-deep/player-swap-and-mods-1.0.2.1.md#27-custom-full-kits-in-game).
