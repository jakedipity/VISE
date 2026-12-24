# GTA VI Xbox Series 1.0.2.1 — Player Swap (`Jason <-> Lucia`), `PersChar`, Vehicle Mod Part System & Dynamic Ped Model Enumeration

Direct static reverse-engineering reference verified against `game_scarlett_master.exe` (Xbox Series `1.0.2.1`, PE64 `ImageBase=0x140000000`, `SizeOfImage=0x0B06D000`, `TimeDateStamp=0x6AF783D4`) and `profiles/natives.1.0.2.1.json`.

Machine-readable companion catalog: [player-swap-and-mods-1.0.2.1.json](player-swap-and-mods-1.0.2.1.json).

---

## Executive Summary

1. **Real Player Character Swap (`Jason <-> Lucia`) & `PersChar` Architecture:**
   - **Three critical corrections** to prior assumptions:
     1. **`PLAYER::CHANGE_PLAYER_PED` (`0xF4F8302A9720DDC6` @ `0x0445C5A0`) does NOT perform a local player swap.** Its implementation (`0x04488250` -> `0x02DE6450`) builds `{ joaat32("script") (0xE7A8CDF1), p2, p3 }`, registers a `0x18`-byte wrapper (`vtable 0x06622FC0`) in `0x0AB76CF8`/`0x0AB76D00`, and dispatches script event `0x24A` (`vtable 0x06383290`) to `g_EventMgr` (`0x0AB7F658`). It never calls the real swap core (`0x01EBA830`), never touches `CPlayerSwitchMgr`, and never moves `CPedECS_C33`.
     2. **`PLAYER::_CHANGE_PLAYER_TO_PED` (`0x0AB768C90340657C` @ `0x044FCEA0`) DOES use its 5th argument (`p4` at `+0x28`).** Its body (`0x0451BC50`) tail-jumps to `CPlayerSwitchMgr::ChangePlayerToPed` (`0x0284A940`), which reads `p4` from `[rsp+0x70]`: when `oldPed != newPed && p4 != 0`, it calls `0x039A94D0(CPedECS_C12(oldPed))`; after a successful swap, it always calls `0x05CD08A0(newPed->ecs_handle)` and additionally calls `0x05CD08A0(oldPed->ecs_handle)` when `p4 == 0`.
     3. **`PLAYER::_CHANGE_PLAYER_PERSCHAR_ASYNC` (`0xA0A1CFBB9A79C349` @ `0x044FCE20`) WILL CRASH if `scriptResourceId = -1` (`0xFFFFFFFF`).** Inside `0x0192D3C0` (`0x0192D6FE`), bit 30 is tested (`bt ebx, 0x1e`): bit 30 set calls `0x014A2270(ebx)`, which masks `ecx &= 0x3FFFFFFF` and dereferences `*(uint64_t*)(*(uintptr_t*)(base + 0x098C4858) + rcx * 8)` -> out-of-bounds read at `+0x1FFFFFFF8` for `-1`. Pass **`0`** (or a live script resource ID).
   - **Single Real Swap Core (`0x01EBA830`):** Called exclusively through `0x05C72EF0` (which brackets `g_bPlayerSwitchInProgress` @ `0x0A9515A0 = 1/0`) from `CPlayerSwitchMgr::ChangePlayerToPed` (`0x0284A940`). There are only **3** entry paths into `0x0284A940` in the entire executable: `PLAYER::_CHANGE_PLAYER_TO_PED`, `PLAYER::_CHANGE_PLAYER_PERSCHAR_ASYNC` (when target `PersChar` ped is already spawned), and `CPlayerSwitchMgr::TickAsyncPersCharChange` (`0x01CA1F10`).
   - **Protagonist `persCharHash` Keys:** **`player_jason` = `0x072B3FF4`** (paired with `0xC0000003` @ `0x00A28898`), **`player_lucia` = `0xD058819F`** (paired with `0xC0000002` @ `0x00A288AA`). Live partner lookup is exposed directly via `PLAYER::_GET_PARTNER_PLAYER_CHARACTER_HASH` (`0x045174B0`, reading `*(uint32_t*)(g_PlayerStoryMgr + 0x138)` @ `0x0A94B7A8`) and `PLAYER::_GET_PARTNER_PED` (`0x020F4DB0`).
2. **GTA VI `1.0.2.1` Vehicle Shop-Item / Mod Part System (`CVehicleModComponent` + Offset-Heap Catalogs):**
   - Disassembled `VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE` (`0xF8D9720AB9633C40` / `_SET_VEHICLE_MOD_ADD`), `VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE` (`0xBAF45734DD937C4E` / `_SET_VEHICLE_MOD_REMOVE`), `VEHICLE::SET_VEHICLE_MOD_KIT` (`0x3A33F4F946FA55EE`), and **16** mod inspection/enumeration natives.
   - Mapped the complete `CVehicleModComponent` (`CVehicleECS_C1E` @ `0x04E68150`, `GlobalECS_G40` @ `0x04E681D0`, `GetCurrentModItemInSlot` @ `0x01244DC0`) and the shared offset-heap catalog architecture rooted at `g_ItemDatabaseBase` (`0x0AB83EC0`): `g_ModItemCatalog` (`0x0AB83EB8`), `g_ModKitCatalog` (`0x0A922F20`), `g_ModSlotCatalog` (`0x093F35B8`), `g_PaintCatalog` (`0x0A922F70`), `g_ModelMetadataCatalog` (`0x0A922F30`), and `0x0A922F28`.
   - Extracted **all 30 binary-referenced vehicle mod slot, category, and part hashes** (19 cracked to exact plaintext names including `BOOST`, `NITROUS_BOOST_BASIC`, `TRACKER`, `BASIC_TRACKER`, `ADVANCED_TRACKER`, `MILITARY_TRACKER`, `CHASSIS`, `UTILITY`, `PROPSET_EXTERIOR`, `PROPSET_INTERIOR`, `INTERIOR_PROPSET`, `INTERIOR`, `INTERIOR_ACCESSORIES`, `CARGO`, `ROOF`, `CONVERTIBLE_ROOF`, `PAINT1_COLOUR`, `PAINT2_COLOUR`, `PAINT3_COLOUR`, plus 11 verified uncracked slot/part hashes with exact x64 proof) and documented both native-based and direct-memory C++20 runtime mod enumerators.
3. **Spawnable `1.0.2.1` Ped Model Discovery & Dynamic Catalog Enumeration:**
   - **New Protagonist/Player Model Hash Discovery:** Found the hardcoded binary `CBaseModelInfo::m_modelHash` (`+0x60`) pair **`0x6B13B6B43F959856`** & **`0xFBF1DAE41545B75D`** checked across **88+ sites** (60 callers of predicate `0x00051B90` + 15/13 inlined checks), explicitly paired with `joaat32("jason")` (`0x257E5BAC`) and `joaat32("lucia")` (`0x2FE5AF54`) at `0x00E8D610` and `0x0150A5E0`, with distinct per-model float tuning (`0.1f` vs `0.8f`) at `0x0141B2D1`.
   - Exhaustive `.rdata`/`.data`/`.text` audit confirms **zero** plaintext ped archetype tables (`a_c_*`, `a_m_*`, `s_m_*`, `mp_*`, `player_*`) exist in the stripped master binary; ped archetypes live in RPF metadata and are loaded into **`CModelInfo`** (`0x076D5C98` slot array, `0x076D5CA0` stride, `0x076D5CA8` `maxSlots`, `0x076D5CC0` occupancy bitmap, `0x076D5CD0`/`0x076D5CD4` hash buckets) and indexed by **`g_ModelMetadataCatalog`** (`0x0A922F30` + `0x0AB83EC0`).
   - Provided complete, SEH-guarded C++20 runtime enumerators to discover **every loaded ped model** (`(byte[info+0x99] & 7) == 6`, `MI_TYPE_PED == 6`) dynamically in-game.

---

## 1. Player Character Swap (`Jason <-> Lucia`) & `PersChar` System (`1.0.2.1`)

### 1.1 Architecture Overview

```mermaid
flowchart TD
    A["PLAYER::SET_PLAYER_MODEL<br/>0x895CEAF912BFC7FF"] -->|"DEAD QUEUE"| A1["Ring buffer 0x06D31698<br/>(0 consumers in master)"]
    B["PLAYER::CHANGE_PLAYER_PED<br/>0xF4F8302A9720DDC6"] -->|"0x04488250 -> 0x02DE6450"| B1["Event 0x24A -> g_EventMgr 0x0AB7F658<br/>(Does NOT call 0x01EBA830!)"]
    C["PLAYER::_CHANGE_PLAYER_TO_PED<br/>0x0AB768C90340657C"] -->|"0x0451BC50 (tail jmp)"| CORE["CPlayerSwitchMgr::ChangePlayerToPed<br/>0x0284A940"]
    D["PLAYER::_CHANGE_PLAYER_PERSCHAR_ASYNC<br/>0xA0A1CFBB9A79C349"] -->|"0x0451BCD0 -> 0x0284AA10"| D1{"PersChar Ped<br/>already spawned?"}
    D1 -->|"Yes"| CORE
    D1 -->|"No: queue at switchMgr+0x10<br/>+ 0x016C3F40(persChar, 0)"| D2["CPlayerSwitchMgr::TickAsyncPersCharChange<br/>0x01CA1F10"]
    D2 -->|"Ped ready"| CORE
    CORE -->|"0x05C72EF0 sets 0x0A9515A0=1"| SWAP["Real Player Ped Swap Core<br/>0x01EBA830"]
    SWAP --> S1["CPedECS_C12 flags + g_PlayerPedPoolIndex (0x0A9B3DB0+0x8B8)"]
    SWAP --> S2["Move CPedECS_C33 (PlayerControl) old -> new"]
    SWAP --> S3["Refresh CPedECS_C26 (Inventory), CPedECS_C4A (Law), CPedECS_C46 (Tasks)"]
    SWAP --> S4["Dispatch Event 0x1E4 (CPlayerPedChangedEvent) -> g_EventMgr"]
```

### 1.2 Exact Native ABI & Disassembly Audit (`PLAYER::`)

All RAGE 9 script natives use 8-byte `scrValue` cells; `Ped` / `Vehicle` / `PersChar` `scrGuid` handles occupy **2 consecutive cells (16 bytes)** loaded with `vmovups xmm0, [rax+off]`.

| Native | Hash | Stub RVA | Impl RVA | Exact Arg Cells (`scrValue* args`) | Return | Live Swap? |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `PLAYER::SET_PLAYER_MODEL` | `0x895CEAF912BFC7FF` | `0x044FCDC0` | `0x0451BDA0` | `+0x00 u8 playerIdx`, `+0x08 u64 modelHash`, `+0x10 BOOL flag` | `void` | **NO** (dead ring buffer `0x06D31698`) |
| `PLAYER::CHANGE_PLAYER_PED` | `0xF4F8302A9720DDC6` | `0x0445C5A0` | `0x04488250` -> `0x02DE6450` | `+0x00 i32 playerIdOrTag`, `+0x08 Ped (16B)`, `+0x18 BOOL p2`, `+0x20 BOOL p3` | `void` | **NO** (posts script event `0x24A` only) |
| `PLAYER::_CHANGE_PLAYER_TO_PED` | `0x0AB768C90340657C` | `0x044FCEA0` | `0x0451BC50` -> `0x0284A940` | `+0x00 u8 playerIdx` (`0`), `+0x08 Ped (16B)`, `+0x18 BOOL bKeepTasks`, `+0x20 BOOL p3`, `+0x28 BOOL p4` | `BOOL` | **YES** (sync, direct to `0x01EBA830`) |
| `PLAYER::_CHANGE_PLAYER_PERSCHAR_ASYNC` | `0xA0A1CFBB9A79C349` | `0x044FCE20` | `0x0451BCD0` -> `0x0284AA10` | `+0x00 u32 persCharHash`, `+0x08 BOOL p1`, `+0x10 BOOL p2`, `+0x18 BOOL p3`, `+0x20 u64 cbHandle`, `+0x28 i32 scriptResId` (`0`, **NEVER `-1`**) | `u64` async handle | **YES** (sync if spawned, else queued) |
| `PLAYER::_GET_PLAYER_CHARACTER_HASH` | `0x6BB683FC651CCE47` | `0x04500A90` | `0x020F4D80` | `+0x00 u8 playerIdx` (`0`) | `u32 persCharHash` | Getter (`0x072B3FF4` / `0xD058819F`) |
| `PLAYER::_GET_PARTNER_PLAYER_CHARACTER_HASH` | `0xD619914E19AA62DD` | `0x045009E0` | `0x045174B0` | *(none)* | `u32 persCharHash` | Reads `*(u32*)(g_PlayerStoryMgr + 0x138)` |
| `PLAYER::_GET_PARTNER_PED` | `0xDA47D31E9BE29968` | `0x04500980` | `0x020F4DB0` | *(none)* | `Ped (16B scrGuid)` | Resolves partner `PersChar` -> `CPed` |
| `PLAYER::GET_PLAYER_PED` | `0x2DFE46C8D8A0DAA1` | `0x045013E0` | — | `+0x00 u8 playerIdx` (`0`) | `Ped (16B scrGuid)` | Resolves local player `CPed` |
| `PLAYER::_GET_PLAYER_CHARACTER_SWAP_ACTIVE` | `0xDDDB538E4C474272` | `0x03E86CF0` | `0x03EB0740` | *(none)* | `BOOL` | Checks active swap state |
| `PLAYER::_IS_PROTAGONIST_PED_READY_FOR_SWITCH` | `0x317FC19343F91A7B` | `0x04503560` | `0x04515750` | `+0x00 Ped (16B scrGuid)` | `BOOL` | Checks if target protagonist ped is switch-ready |
| `PLAYER::_IS_STORY_CHARACTER_UNLOCKED` | `0xCEB79E5C9BB2370A` | `0x04503BE0` | `0x04515460` | `+0x00 u32 persCharHash` | `BOOL` | Story unlock check |
| `PLAYER::_IS_IN_USE_STORY_CHARACTER` | `0xBEBA30120A24985E` | `0x04502DA0` | `0x04515B90` | `+0x00 u32 persCharHash` | `BOOL` | Checks if story character is active |

#### Key Disassembly Findings

1. **Why `PLAYER::CHANGE_PLAYER_PED` (`0x04488250` -> `0x02DE6450`) is NOT the real swap:**
   - `0x04488250` validates `CPed*` via `0x0526E340`, constructs a 12-byte descriptor `{ 0xE7A8CDF1 (joaat32("script")), p2, p3 }`, and calls `0x02DE6450`.
   - `0x02DE6450` inserts a `0x18`-byte heap wrapper (`vtable 0x06622FC0`, `+0x10 = pedPoolHandle`) into a map at `0x0AB76CF8` / `0x0AB76D00` and queues event `0x24A` (`vtable 0x06383290`) into `g_EventMgr` (`0x0AB7F658`). It never invokes `0x01EBA830`.
2. **Inside the real swap core `0x01EBA830(CPed* oldPed, CPed* newPed, bool bKeepTasks, bool bArg3)`:**
   - Only caller in the entire binary: `0x05C72EF0` (sets `g_bPlayerSwitchInProgress` @ `0x0A9515A0 = 1`, calls `0x01EBA830`, clears `0x0A9515A0 = 0`).
   - Rejects self-swap (`oldPed == newPed` returns `false`).
   - Transfers `CPedECS_C12 + 0x2B` player ownership bits (`0x05BDB450` -> `0x01DD5FA0`) and updates `g_PlayerPedPoolIndex` (`[0x0A9B3DB0] + 0x8B8` via `0x05551AD0`).
   - Validates `CPedECS_C12 + 0x2B` bit `0x02` (`IsPlayerCapable`) and bit `0x01 == 0` in `0x056FACA0`.
   - Attaches `CPedECS_C33` (`CPedPlayerControlComponent`, local component `0x33`) to `newPed` (`0x05A87A70`) and detaches/resets `oldPed`'s (`0x059BAEF0`).
   - Refreshes `CPedECS_C26` (`CPedInventoryComponent` via `0x004DD490` -> `0x00C7A0F0`), transfers wanted/law component `CPedECS_C4A` (`0x00D01E10` -> `0x05ECB540`), resets task/intelligence trees (`CPedECS_C46`) and locomotion (`CPedECS_C2C`).
   - Dispatches event `0x1E4` (`CPlayerPedChangedEvent`, `vtable 0x062512F0`) via `0x05CC9B50` to `g_EventMgr` (`0x0AB7F658`).
   - Note: `g_LocalPlayerPed` (`0x0AB56E38`) has only **1** write site in the binary (`0x05C222F5`, synchronized from the player manager on the frame update).
3. **Exact `p4` semantics in `PLAYER::_CHANGE_PLAYER_TO_PED` (`0x0284A940`):**
   - `0x0451BC50` checks `playerIndex == 0` (`0x004B0330`), resolves `CPed*` (`0x0526E340`), fetches `CPlayerSwitchMgr` (`0x05506990`), and tail-jumps to `0x0284A940`.
   - `0x0284A940` loads `p4` from `[rsp+0x70]`: if `oldPed != newPed && p4 != 0`, calls `0x039A94D0(CPedECS_C12(oldPed))`; after `0x05C72EF0` returns `true`, calls `0x05CD08A0(newPed->ecs_handle)`, and if `p4 == 0` also calls `0x05CD08A0(oldPed->ecs_handle)`.
   - Crucially, **`PLAYER::_CHANGE_PLAYER_TO_PED` does NOT call `0x0192D3C0` and has ZERO script-TLS handle-wrapper dependency!**
4. **`scriptResourceId = -1` crash trap in `PLAYER::_CHANGE_PLAYER_PERSCHAR_ASYNC` (`0x0451BCD0` -> `0x0192D3C0`):**
   - `0x0451BCD0` calls `0x058F67F0(&outGuid, persCharHash)` (`_CREATE_PERSISTENT_CHARACTER`, requires active `scrThread` state `!= 7`), fires event `0x1E3` (`0x05CC9AC0`), then calls `0x0192D3C0` (requires `gs:[0x58]->[0]+0x1478`).
   - At `0x0192D6FE`, `bt ebx, 0x1e` checks bit 30 of `scriptResourceId`:
     - Bit 30 **clear** (`0` or valid `0..0x3FFFFFFF` not in TLS table -> `0x0192D46C` jumps to `0x0192D753`: `xor ecx, ecx`, passing `NULL` safely to `0x012D1D40`).
     - Bit 30 **set** (e.g. `-1 = 0xFFFFFFFF`) calls `0x014A2270(ebx)`:
       ```asm
       0x014A2270: mov rax, qword ptr [rip + 0x84225e1] ; [rva=0x098C4858]
       0x014A2277: and ecx, 0x3fffffff                  ; rcx = 0x3FFFFFFF for -1!
       0x014A227D: mov rax, qword ptr [rax + rcx*8]     ; OOB CRASH (+0x1FFFFFFF8)!
       ```
   - **Rule:** Always pass `scriptResourceId = 0` (never `-1`).

### 1.3 Dual-Layer `PersChar` System & Protagonist Constants

GTA VI `1.0.2.1` splits persistent characters into two linked layers:

| Layer | Struct | Lookup Function / Global | Key Type | Key Offsets |
| :--- | :--- | :--- | :--- | :--- |
| **Config Layer** | `CPersistentCharacterInfo*` | `0x04FCD1C0` (Swiss-table `0x078B0DC0`/`0x078B0DC8`, stride `0x110`) | `u32 persCharHash` (`joaat32`) | `+0x00 u32 persCharHash`, `+0x08 u64 modelHash (MM3-64)`, `+0x14 u32 outfitHash`, `+0x1C u32 persCharType`, `+0x3C u32 nameHash`, `+0x180 CPersistentCharacter* liveInst` |
| **Live Instance Layer** | `CPersistentCharacter*` | `0x05168730` (chained map `[0x0A9EC8E8]`) OR `0x00445600`->`0x00445650` (RTTI `0x830B8272`) OR from `CPed*` via `CPedECS_C30` (`0x04E23C00` -> `+0x48` -> `0x052EFD90` `[0x0A9EC8F0]`) | `u32 persCharHash` OR `16B PersChar scrGuid` OR `CPed*` | `+0x38 entityRef*` (`+0xC0` entity ptr, `+0xCC` ready byte, `+0x1B0` ped pool handle -> `0x04FDEC90` against `RawPedPool` `0x0ABB6918`), `+0x50 CPersistentCharacterInfo*` |

#### Protagonist Identifiers (`1.0.2.1`)

| Protagonist | `persCharHash` (`joaat32`) | Short Name (`joaat32`) | Story/Slot ID | Secondary Hash (`0x03316B0F`) | Binary Proof |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Jason** | `0x072B3FF4` (`player_jason`) | `0x257E5BAC` (`jason`) | `0xC0000003` | `0x25350E5C` | `0x00A28898`, `0x0284858E`, `0x03316B0F`, `0x00E8D641`, `0x0150A611` |
| **Lucia** | `0xD058819F` (`player_lucia`) | `0x2FE5AF54` (`lucia`) | `0xC0000002` | `0xB3634B85` | `0x00A288AA`, `0x0284858E`, `0x03316B16`, `0x00E8D649`, `0x0150A61F` |

#### Verified `PERSCHAR::` Native Reference

| Native | Hash | Stub RVA | Impl RVA | Exact Args | Return | Layer |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `PERSCHAR::_CREATE_PERSISTENT_CHARACTER` | `0x9A7C26AEB0891C98` | `0x04BC9120` | `0x058F67F0` | `+0x00 u32 persCharHash` | `PersChar (16B scrGuid)` | Live (spawns/gets instance; requires active `scrThread`) |
| `PERSCHAR::_QUERY_PERSCHAR_INDEX_FROM_HASH` | `0xCFF4391AEED220A9` | `0x04BD3B00` | `0x04BE5C70` | `+0x00 u32 persCharHash` | `PersChar (16B scrGuid)` | Live (`0x05168730` lookup, read-only) |
| `PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX` | `0xC2AFEF69CD5E1C47` | `0x04BCDD80` | `0x006AFCB0` | `+0x00 Ped (16B scrGuid)` | `PersChar (16B scrGuid)` | Live (`CPedECS_C30` `0x04E23C00` -> `0x052EFD90`) |
| `PERSCHAR::_GET_PERSCHAR_PED_INDEX` | `0x9351E011CE38F58E` | `0x04BCE040` | `0x00445590` | `+0x00 PersChar (16B scrGuid)` | `Ped (16B scrGuid)` | Live (`persChar+0x38` -> `0x04FDEC90`) |
| `PERSCHAR::_GET_PERSCHAR_INFO_HASH` | `0xE14D40F7F7B2B95D` | `0x04BCDE10` | `0x02145360` | `+0x00 PersChar (16B scrGuid)` | `u32 persCharHash` | Live -> Config (`*(u32*)(*(void**)(pc+0x50))`) |
| `PERSCHAR::_GET_PERSCHAR_MODEL_NAME` | `0x39FE8C2E5FF208F9` | `0x04BCDF30` | `0x05887170` | `+0x00 u32 persCharHash` | `u64 modelHash (MM3-64)` | Config (`*(u64*)(info+0x08)`) |
| `PERSCHAR::_GET_PERSCHAR_NAME` | `0x45651669594B90BA` | `0x04BCDF80` | `0x05E8F210` | `+0x00 u32 persCharHash` | `u32 nameHash` | Config (`*(u32*)(info+0x3C)`) |
| `PERSCHAR::_GET_PERSCHAR_TYPE` | `0x383FE10E9DA2DA5C` | `0x04BCE180` | `0x04BE93F0` | `+0x00 u32 persCharHash` | `u32 type` | Config (`*(u32*)(info+0x1C)`) |
| `PERSCHAR::_IS_PERSISTENT_CHARACTER_VALID` | `0x6ECCAA0C7FF20C03` | `0x04BD1F90` | `0x021448C0` | `+0x00 PersChar (16B scrGuid)` | `BOOL` | Live (`0x00445600` non-null) |
| `PERSCHAR::_IS_PERSISTENT_CHARACTER_ENTITY_READY` | `0xCD0642905E055F22` | `0x04BD1E70` | `0x04BE6D70` | `+0x00 u32 persCharHash` | `BOOL` | Config -> Live (`info+0x180->+0x38->+0xC0 != 0 && +0xCC`) |
| `PERSCHAR::_FORCE_SPAWN_PERSCHAR` | `0x88668B8DF3523C56` | `0x04BCA310` | `0x016C3EC0` | `+0x00 PersChar (16B scrGuid)` | `Ped (16B scrGuid)` | Live (forces spawn of `PersChar` ped) |
| `PERSCHAR::_FORCE_SPAWN_PERSCHAR_ASYNC` | `0x6938061DC7C7076C` | `0x04BCA2A0` | `0x04BEC250` | `+0x00 PersChar (16B)`, `+0x10 u64 cb`, `+0x18 i32 scriptResId` | `u64 asyncHandle` | Live (async spawn via `0x0192D3C0`) |
| `PERSCHAR::_SET_PERSCHAR_MODEL` | `0xB5A5A173743AAAFC` | `0x04BDADF0` | `0x04BDFB80` | `+0x00 u32 persCharHash`, `+0x08 u64 modelHash` | `void` | Config |
| `PERSCHAR::_SET_PERSCHAR_OUTFIT` | `0x12E2F421D207632D` | `0x04BDAE40` | `0x04BDFAD0` | `+0x00 u32 persCharHash`, `+0x08 u32 outfitHash` | `void` | Config (`info+0x14`) |

### 1.4 Verified C++20 Call Sequences & Free-Roam Preconditions

> **Runtime Preconditions & Free-Roam Risks:**
> - **Path A (`PLAYER::_CHANGE_PLAYER_TO_PED`)** is the **safest free-roam path** when the partner ped is already streamed/spawned (or after spawning a target `PersChar` ped). It calls `0x0284A940` directly without `scrThread` TLS handle allocation.
> - **Path B (`PLAYER::_CHANGE_PLAYER_PERSCHAR_ASYNC`)** works even when the target protagonist (`player_jason` / `player_lucia`) is NOT currently spawned in the world, because `0x0284AA10` queues the request on `CPlayerSwitchMgr+0x10` and `0x016C3F40` streams/spawns the `PersChar` before `0x01CA1F10` completes the swap. **HOWEVER:**
>   1. Path B **MUST** run on an active `scrThread` with valid TLS (`gs:[0x58]->[0]+0x1478`, `scrThread::state != 7`) — invoking from a render/overlay thread will crash inside `0x058F67F0` or `0x0192D3C0`.
>   2. Pass `scriptResourceId = 0` (**NEVER `-1`**).
>   3. Swapping during an active scripted mission that locks protagonist state, during an existing switch (`*(uint8_t*)(base + 0x0A9515A0) != 0`), or while in a vehicle cutscene can desync mission scripts or leave the camera attached to the old ped until `0x05CD08A0` finishes. Always check `g_bPlayerSwitchInProgress == 0` first.
>   4. For arbitrary non-protagonist NPC `CPed*` swaps via `_CHANGE_PLAYER_TO_PED`, `0x056FACA0` checks `CPedECS_C12 + 0x2B` bit `0x02` (`IsPlayerCapable`) and bit `0x01 == 0`. Protagonist `PersChar` peds (`Jason`, `Lucia`) already satisfy this flag.

```cpp
// Verified GTA VI 1.0.2.1 Player Swap Sequences (Jason <-> Lucia)
// Must be invoked from a live script-thread hook (scrThread state != 7).

namespace gta6_swap {
    constexpr uint32_t kPersCharJason = 0x072B3FF4u; // joaat32("player_jason")
    constexpr uint32_t kPersCharLucia = 0xD058819Fu; // joaat32("player_lucia")

    struct ScrGuid { uint64_t lo = 0, hi = 0; bool valid() const { return lo != 0; } };

    // Native hashes verified against profiles/natives.1.0.2.1.json
    constexpr uint64_t kGetPlayerCharHash          = 0x6BB683FC651CCE47ULL;
    constexpr uint64_t kGetPartnerCharHash         = 0xD619914E19AA62DDULL;
    constexpr uint64_t kGetPartnerPed              = 0xDA47D31E9BE29968ULL;
    constexpr uint64_t kQueryPersCharFromHash      = 0xCFF4391AEED220A9ULL;
    constexpr uint64_t kGetPersCharPedIndex        = 0x9351E011CE38F58EULL;
    constexpr uint64_t kIsPersCharEntityReady      = 0xCD0642905E055F22ULL;
    constexpr uint64_t kChangePlayerToPed          = 0x0AB768C90340657CULL;
    constexpr uint64_t kChangePlayerPersCharAsync  = 0xA0A1CFBB9A79C349ULL;

    // Path A: Synchronous swap when target protagonist Ped is already spawned
    // (e.g., partner is nearby or live PersChar entity is ready). Zero scrThread TLS handle risk.
    template <typename InvokeFn>
    bool SwapToProtagonistSync(uintptr_t gameBase, uint32_t targetPersCharHash, InvokeFn&& invoke) {
        // Guard against re-entrant switch (g_bPlayerSwitchInProgress @ 0x0A9515A0)
        if (*reinterpret_cast<const uint8_t*>(gameBase + 0x0A9515A0) != 0)
            return false;

        // Skip self-swap
        uint32_t curHash = invoke.template CallU32(kGetPlayerCharHash, uint64_t{0});
        if (curHash == targetPersCharHash)
            return true;

        // 1) Try live partner ped if target matches current partner
        ScrGuid targetPed{};
        uint32_t partnerHash = invoke.template CallU32(kGetPartnerCharHash);
        if (partnerHash == targetPersCharHash) {
            targetPed = invoke.template CallGuid(kGetPartnerPed);
        }
        // 2) Fallback: resolve live PersChar by hash -> Ped handle
        if (!targetPed.valid() && invoke.template CallBool(kIsPersCharEntityReady, uint64_t{targetPersCharHash})) {
            ScrGuid pc = invoke.template CallGuid(kQueryPersCharFromHash, uint64_t{targetPersCharHash});
            if (pc.valid()) {
                targetPed = invoke.template CallGuid(kGetPersCharPedIndex, pc.lo, pc.hi);
            }
        }
        if (!targetPed.valid())
            return false; // Target not spawned yet -> use Path B

        // Exact 6-cell ABI for PLAYER::_CHANGE_PLAYER_TO_PED (0x0AB768C90340657C):
        //   +0x00: playerIndex = 0
        //   +0x08..+0x10: Ped (16B scrGuid)
        //   +0x18: bKeepTasks = 0
        //   +0x20: p3 = 0
        //   +0x28: p4 = 0 (ensures 0x05CD08A0 runs on both newPed & oldPed)
        return invoke.template CallBool(
            kChangePlayerToPed,
            uint64_t{0}, targetPed.lo, targetPed.hi,
            uint64_t{0}, uint64_t{0}, uint64_t{0});
    }

    // Path B: Async PersChar swap (works even if target protagonist is NOT spawned).
    // MUST run inside a valid scrThread (state != 7, TLS gs:[0x58]->[0]+0x1478 valid).
    template <typename InvokeFn>
    uint64_t SwapToProtagonistAsync(uintptr_t gameBase, uint32_t targetPersCharHash, InvokeFn&& invoke) {
        if (*reinterpret_cast<const uint8_t*>(gameBase + 0x0A9515A0) != 0)
            return 0;

        // Exact 6-cell ABI for PLAYER::_CHANGE_PLAYER_PERSCHAR_ASYNC (0xA0A1CFBB9A79C349):
        //   +0x00: persCharHash (0x072B3FF4 = Jason, 0xD058819F = Lucia)
        //   +0x08: p1 = 0, +0x10: p2 = 0, +0x18: p3 = 0
        //   +0x20: callbackOrHandle = 0
        //   +0x28: scriptResourceId = 0  <-- CRITICAL: NEVER pass -1 (crashes 0x014A2270!)
        return invoke.template CallU64(
            kChangePlayerPersCharAsync,
            uint64_t{targetPersCharHash},
            uint64_t{0}, uint64_t{0}, uint64_t{0},
            uint64_t{0}, uint64_t{0});
    }
}
```

---

## 2. GTA VI `1.0.2.1` Vehicle Shop-Item & Mod Part System

### 2.1 Why Classic GTA V Mod Natives Are Gone

GTA VI `1.0.2.1` replaced GTA V's integer-indexed mod slots (`SET_VEHICLE_MOD(veh, modType, modIndex)`) with a **hash-addressed shop-item & mod-kit component system** backed by a unified offset-based item database heap (`g_ItemDatabaseBase` @ `RVA 0x0AB83EC0`).

Note on `VEHICLE::SET_VEHICLE_MOD_KIT` (`0x3A33F4F946FA55EE` @ `0x04A93DF0` -> `0x04A9CCF0`):
- Unlike GTA V (where `SET_VEHICLE_MOD_KIT(veh, 0)` was mandatory before modding), `0x04A9CD1C` explicitly **rejects `arg1 <= 0`** unless `arg1 == -1` (which clears the mod kit via `0x03D46040`). Positive values call `0x03D45FF0(modComp, modKitId)`. Vehicles spawn with `fittedModKitHash` (`modComp + 0x2E0`) already populated, so **`VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE` works directly without calling `SET_VEHICLE_MOD_KIT(veh, 0)`.**

### 2.2 Global Offset-Heap Catalog Architecture

Every item catalog shares the same `CItemCatalogIndex` header structure. Entry offsets are 32-bit byte deltas from `*(uintptr_t*)(gameBase + 0x0AB83EC0)` (`g_ItemDatabaseBase`):

```cpp
struct CItemCatalogIndex {
    uint8_t   _pad00[0x10];
    uint32_t  capacity;      // +0x10
    uint32_t  count;         // +0x14
    uint32_t* offsets;       // +0x18: entry = offsets[i] ? (g_ItemDatabaseBase + offsets[i]) : nullptr
    uint8_t   bSorted;       // +0x20: 1 => binary search eligible
    uint8_t   bDirty;        // +0x21: 0 => binary search active; 1 => linear scan
};
```

| Global RVA | Catalog Name | Entry Key (`entry + 0x20`) | Valid Flag | Purpose & Verified Consumers |
| :--- | :--- | :--- | :--- | :--- |
| `0x0AB83EC0` | `g_ItemDatabaseBase` | *(base `uintptr_t`)* | — | Base address added to every non-zero `uint32_t` catalog offset |
| `0x0AB83EB8` | `g_ModItemCatalog` | `u32 modItemHash` | `*(u8*)(e+0x19)==1` | `CModItemInfo*` database (`+0x10 = CModItemMeta*`: `meta+0x0C = slotHash`, `meta+0x18 = categoryHash`). Used by `_ADD_MOD_ITEM_TO_VEHICLE`, `_REMOVE_MOD_ITEM_FROM_VEHICLE`, `_GET_VEHICLE_MOD_CATEGORY_FROM_ITEM` (`0x04AAAE80`) |
| `0x0A922F20` | `g_ModKitCatalog` | `u32 modKitHash` | `*(u8*)(e+0x19)==1` | `CModKitInfo*` database keyed by `modComp + 0x2E0` (`fittedModKitHash`). Used by `_GET_MOD_KIT_ITEMS` (`0x04AB00A0`), `_GET_MOD_SLOTS_FOR_VEHICLE` (`0x03816DB0`), `_GET_VEHICLE_MODEL_FROM_ITEM` (`0x04AAAD00`) |
| `0x093F35B8` | `g_ModSlotCatalog` | `u32 slotHash` | — | Maps `slotHash` -> bit index `0..0x41F` in `modComp + 0x3D0`. Used by `VEHICLE::_GET_VEHICLE_MOD_FLAG` (`0x03D45710`) and slot bitset updates (`0x054B89C0`) |
| `0x0A922F70` | `g_PaintCatalog` | `u32 paintHash` | `*(u8*)(e+0x19)==1` | Paint definitions (RGB & finish). Used by `0x035E1728` and `_GET_PURCHASABLE_PAINT_RGB` (`0x04A858D0`) |
| `0x0A922F30` | `g_ModelMetadataCatalog` | **`u64 modelHash`** (MM3-64) | `*(u8*)(e+0x19)==1` | 64-bit model metadata catalog (`0x00077E66`, `0x000C6701`; 76 binary refs) |
| `0x0A922F28` | `g_ModItemChassisCatalog` | `u32 modItemHash` | `*(u8*)(e+0x19)==1` | Used by `_IS_MOD_ITEM_FOR_CHASSIS_SLOT` (`0x04AA8370` -> `0x055BD340` checking `0xD418625E` `CHASSIS` in `meta+0x34/+0x38` stride `0x40`) |

### 2.3 `CVehicleModComponent` & `CModKitInfo` Memory Layout

Component getters (taking `uint32_t ecsHandle = *(uint32_t*)(vehPtr + 0x9C)`):
- **`CVehicleECS_C1E`** (`0x04E68150`, 151 callers) — direct vehicle mod component lookup.
- **`GlobalECS_G40`** (`0x04E681D0`, 48 callers) — global ECS lookup returning the same `CVehicleModComponent*`.
- **`GetCurrentModItemInSlot`** (`0x01244DC0(u32* outItemHash, u32 ecsHandle, u32 slotHash)`, 17 callers) — calls `0x04E681D0`, scans `installedMods[0..installedModCount-1]`, compares `item->+0x10->+0x0C == slotHash`, writes `item->+0x20` (or `0`).

| Struct | Offset | Type | Field | Binary Proof |
| :--- | :--- | :--- | :--- | :--- |
| `CVehicleModComponent` | `+0x260` | `CBitset` | Installed trait/component bitmask | `0x04E68257` |
| `CVehicleModComponent` | `+0x288` | `CPendingModList*` | Pending-add queue (`+0x08 cap`, `+0x0C count`, `+0x10 CModItemInfo*[]`) | `0x03D1E490` (`ApplyVehicleModItem`) |
| `CVehicleModComponent` | `+0x290` | `CPendingModList*` | Pending-remove queue (`+0x08 cap`, `+0x0C count`, `+0x10 CModItemInfo*[]`) | `0x03D1E200` (`RemoveVehicleModItem`) |
| `CVehicleModComponent` | `+0x2E0` | `u32` | `fittedModKitHash` (key into `g_ModKitCatalog` `0x0A922F20`) | `0x04AB0104`, `0x03816DE1` |
| `CVehicleModComponent` | `+0x304` | `u32` | `installedModCount` | `0x01244DC0`, `0x035E16D5`, `0x04AB050A` |
| `CVehicleModComponent` | `+0x308` | `CModItemInfo**` | `installedMods` array | `0x01244DC0`, `0x035E16DB`, `0x04E68290` |
| `CVehicleModComponent` | `+0x324` | `u32` | `activeSlotCount` (stride `0x0C` entries) | `0x00049790`, `0x04E6810F` |
| `CVehicleModComponent` | `+0x328` | `CActiveSlotEntry*` | `activeSlots` (`+0x00 u32 slotHash`, stride `0x0C`) | `0x00049790` |
| `CVehicleModComponent` | `+0x3D0` | `u32[34]` | Occupied-slot bitset (bits `0..0x41F`, indexed via `g_ModSlotCatalog` `0x093F35B8`) | `0x03D45710` |
| `CModItemInfo` | `+0x10` | `CModItemMeta*` | Metadata pointer (`meta+0x0C = u32 slotHash`, `meta+0x18 = u32 categoryHash`) | `0x03D44F6D`, `0x03D1EDB2`, `0x04AAAE80` |
| `CModItemInfo` | `+0x19` | `u8` | Validity flag (`== 1` valid) | `0x04AA8425`, `0x04AB01C0` |
| `CModItemInfo` | `+0x20` | `u32` | `modItemHash` (`joaat32`) | `0x03D1EDD1`, `0x03D1E9C5` |
| `CModKitInfo` | `+0x19` | `u8` | Validity flag (`== 1` valid) | `0x04AB01C0`, `0x03816E97` |
| `CModKitInfo` | `+0x20` | `u32` | `modKitHash` | `0x04AB014E`, `0x03816E28` |
| `CModKitInfo` | `+0x4C` | `u32` | `groupCount` | `0x04AB01CA`, `0x03816EA1` |
| `CModKitInfo` | `+0x50` | `CModGroupEntry**` | `groups`: `group+0x28` (`0x009672D0`) = `{cap, itemCount, CModItemInfo** items}`; `*(void**)(group+0x10)+0x10` (`0x0073B020`) = `{cap, slotCount, u32* slotHashes}` | `0x04AB01E0..0x04AB0229`, `0x03816EAD..0x03816ED6` |

### 2.4 Vehicle Mod Natives ABI (`1.0.2.1`)

| Native | Hash | Stub RVA | Impl RVA | Exact Arg Cells | Return |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE` | `0xF8D9720AB9633C40` | `0x04A7E390` | `0x04ABE000` -> `0x03D1E490` | `+0x00 Vehicle (16B)`, `+0x10 u32 modItemHash`, `+0x18 u8/BOOL p2` (pass `0`) | `void` |
| `VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE` | `0xBAF45734DD937C4E` | `0x04A8CF40` | `0x04AA5360` -> `0x03D1E200` | `+0x00 Vehicle (16B)`, `+0x10 u32 modItemHash` | `void` |
| `VEHICLE::SET_VEHICLE_MOD_KIT` | `0x3A33F4F946FA55EE` | `0x04A93DF0` | `0x04A9CCF0` | `+0x00 Vehicle (16B)`, `+0x10 i32 kitId` (`>0` sets, `-1` clears, `0` no-op) | `void` |
| `VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE` | `0x5F92584040AFFA8B` | `0x04A82780` | `0x04AB35E0` -> `0x01244DC0` | `+0x00 Vehicle (16B)`, `+0x10 u32 slotHash` | `u32 modItemHash` (`0`/`-1` none) |
| `VEHICLE::_IS_MOD_INSTALLED_ON_VEHICLE` | `0x2A3EF9B7C56C783A` | `0x04A89070` | `0x04AA8440` -> `0x03817CB0` | `+0x00 Vehicle (16B)`, `+0x10 u32 modItemHash` | `BOOL` |
| `VEHICLE::_GET_VEHICLE_MOD_CATEGORY_FROM_ITEM` | `0x40A1B1F0CA052032` | `0x04A86B80` | `0x04AAAE80` | `+0x00 u32 modItemHash` | `u32 categoryHash` (`-1` invalid) |
| `VEHICLE::_GET_VEHICLE_MOD_ITEM_SLOT` | `0xAC7E989CA0303B7A` | `0x04A86C40` | `0x04AAADF0` -> `0x03817BC0` | `+0x00 u32 modItemHash` | `u32 slotHash` (`-1` invalid) |
| `VEHICLE::_GET_VEHICLE_MOD_FLAG` | `0x49332DB0E89E355E` | `0x04A86BE0` | `0x04AAAE20` -> `0x03D45710` | `+0x00 Vehicle (16B)`, `+0x10 u32 slotOrFlagHash` | `BOOL` (tests bit in `modComp+0x3D0`) |
| `VEHICLE::_IS_MOD_ITEM_FOR_CHASSIS_SLOT` | `0x6926DC255AACE5BE` | `0x04A890D0` | `0x04AA8370` -> `0x055BD340` | `+0x00 u32 modItemHash` | `BOOL` |
| `VEHICLE::_PRELOAD_MOD_ITEM_ASSET` | `0x813BB26FB97959B2` | `0x04A8C600` | `0x04AA5870` | `+0x00 u32 modItemHash` | `void` |
| `VEHICLE::_GET_PURCHASABLE_PAINT_RGB` | `0xCC9674C536710C5C` | `0x04A858D0` | `0x04AADA80` | `+0x00 u32 paintHash`, `+0x08 i32* r`, `+0x10 i32* g`, `+0x18 i32* b` | `BOOL` |
| `VEHICLE::_GET_MOD_SLOTS_FOR_VEHICLE` | `0x2E5604C482904422` | `0x04A845C0` | `0x04AAFF30` -> `0x03816DB0` | `+0x00 Vehicle (16B)`, `+0x10 scrArray** outSlots` | `void` (populates RAGE script array) |
| `VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE` | `0xA94B764BC661FD57` | `0x04A844F0` | `0x04AB04A0` | `+0x00 Vehicle (16B)`, `+0x10 scrArray** outItems` | `void` (populates RAGE script array) |
| `VEHICLE::_GET_MOD_KIT_ITEMS` | `0x16622DEA083F0D14` | `0x04A84550` | `0x04AB00A0` | `+0x00 Vehicle (16B)`, `+0x10 scrArray** outItems` | `BOOL` |
| `VEHICLE::_GET_MOD_ITEMS_IN_SLOT_ON_VEHICLE` | `0xE51D7285C47A12D1` | `0x04A84490` | `0x04AB0620` | `+0x00 Vehicle (16B)`, `+0x10 u32 slotHash`, `+0x18 scrArray** outItems` | `void` |
| `VEHICLE::_GET_MOD_ITEMS_FOR_SLOT` | `0x0E0FD900737C79F8` | `0x04A84430` | `0x04AB0790` | `+0x00 Vehicle (16B)`, `+0x10 u32 slotHash`, `+0x18 scrArray* filter`, `+0x20 scrArray** outItems` | `void` |

> **Important:** The `scrArray**` enumeration natives (`_GET_MOD_SLOTS_FOR_VEHICLE`, `_GET_MOD_ITEMS_ON_VEHICLE`, `_GET_MOD_KIT_ITEMS`) allocate RAGE script-heap managed arrays via `0x00AEB590` (checking script-heap bounds `0x0ABCE178`/`0x0ABCE1E8`). For C++ trainers/plugins, **direct memory enumeration of `CVehicleModComponent` + `g_ModKitCatalog` + `g_ModItemCatalog` (Section 2.6) is dramatically safer, faster, and works on any thread with zero script-heap allocations.**

### 2.5 All Binary-Referenced Vehicle Mod Slot, Category & Part Hashes (`1.0.2.1`)

#### A. Verified & Cracked Mod Slots / Categories (15 Plaintext Hashes)

| Hash (`joaat32`) | Plaintext Name | Kind | Binary Proof (`game_scarlett_master.exe`) |
| :--- | :--- | :--- | :--- |
| `0xD418625E` | `CHASSIS` | Slot / Category | Static init `0x03CF08A5` -> `0x092E1420`; `0x01620645`; `0x055BD34C` (`_IS_MOD_ITEM_FOR_CHASSIS_SLOT`); `0x020947ED` |
| `0xDAF5042E` | `UTILITY` | Slot / Category | Static init `0x03CF08BC` -> `0x092E1424`; `0x02094815` -> `0x01244DC0` |
| `0x232D2B5F` | `PROPSET_EXTERIOR` | Slot / Category | Static init `0x03CF08D3` -> `0x092E1428`; `0x0008FD76`; `0x02094830` -> `0x01244DC0` |
| `0xAC89920D` | `PROPSET_INTERIOR` | Slot / Category | `0x0008FD7D` (paired directly with `PROPSET_EXTERIOR` before `0x04E681D0`) |
| `0x9E7C10CF` | `INTERIOR_PROPSET` | Slot / Category | Static init `0x03CF08EA` -> `0x092E142C`; `0x0209484B` -> `0x01244DC0` |
| `0x216993EA` | `INTERIOR` | Slot / Category | Static init `0x03CF0901` -> `0x092E1430`; `0x02094866` -> `0x01244DC0` |
| `0xD628C6AD` | `INTERIOR_ACCESSORIES` | Slot / Category | Static init `0x03CF0918` -> `0x092E1434`; `0x02094881` -> `0x01244DC0` |
| `0xF225A922` | `CARGO` | Slot / Category | Static init `0x03CF092F` -> `0x092E1438`; `0x04ABBAC9` -> `0x03D1ED80` + `0x03D1E200`; `0x020948A0` |
| `0xBC96A7E5` | `ROOF` | Slot / Category | Static init `0x03CF0946` -> `0x092E143C`; `0x04E68104` -> `0x00049790`; `0x04EBF63D` |
| `0xA67FA144` | `CONVERTIBLE_ROOF` | Slot | `0x04E6811D` -> `0x00049790` (paired with `ROOF` `0xBC96A7E5` on `modComp+0x324/+0x328`) |
| `0xCF237743` | `BOOST` | Slot / Category | Nitrous category/slot hash (`scarlett_runtime.hpp`) |
| `0x8C570222` | `TRACKER` | Slot | `0x01B32B41` & `0x02B23422` -> `0x01244DC0` (`GetCurrentModItemInSlot`) |
| `0xFDB508CB` | `PAINT1_COLOUR` | Slot | `0x035E16E2` -> `0x03D44F40`; `0x01620687` -> `0x04E682E0` (writes RGB to `rsi+0x00`) |
| `0x96853611` | `PAINT2_COLOUR` | Slot | `0x01620675` -> `0x04E682E0` (writes RGB to `rsi+0x0C`) |
| `0x5A3D8325` | `PAINT3_COLOUR` | Slot | `0x01620680` -> `0x04E682E0` (writes RGB to `rsi+0x18`) |

#### B. Verified & Cracked Mod Part / Item Hashes (4 Plaintext + 3 Uncracked Part Hashes)

| Hash (`joaat32`) | Plaintext Name | Slot / Role | Binary Proof |
| :--- | :--- | :--- | :--- |
| `0x587B20F4` | `NITROUS_BOOST_BASIC` | `BOOST` part | Verified nitrous shop item for `VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE` (`0xF8D9720AB9633C40`) |
| `0x8BC8BE8D` | `BASIC_TRACKER` | `TRACKER` tier 1 (flag `0x2000`) | `0x01B32B58` (compared against `0x01244DC0(veh, TRACKER)`) |
| `0x3A402C7E` | *(uncracked)* | `TRACKER` tier 2 (flag `0x4000`) | `0x01B32B8A` (compared against `0x01244DC0(veh, TRACKER)`) |
| `0xBCD8A25F` | `ADVANCED_TRACKER` | `TRACKER` tier 3 (flag `0x8000`) | `0x01B32B63`, `0x02B23442` |
| `0x2147F71C` | *(uncracked)* | `TRACKER` tier 4 (flag `0x10000`) | `0x01B32B74`, `0x02B2343B` |
| `0x6CFDDD3E` | `MILITARY_TRACKER` | `TRACKER` tier 5 (flag `0x20000`) | `0x01B32B7F`, `0x02B23434` |
| `0x90FCAD07` | *(uncracked)* | Mod item hash | `0x02D54764` -> `0x03D1E9B0` (`HasInstalledModItemHash` on `modComp+0x304/+0x308`) |

#### C. Additional Binary-Verified Uncracked Mod Slot Hashes (8 Slots)

| Hash (`joaat32`) | Context & Binary Proof |
| :--- | :--- |
| `0x32A87BF6` | `0x035E17DD` -> `0x03D44F40` (`FindInstalledModItemBySlot`), paired with `PAINT1_COLOUR` (`0xFDB508CB`) reading paint catalog `0x0A922F70` (secondary/pearlescent/accent paint slot) |
| `0xAD04B881` | `0x0162062F` -> `0x04E682E0` -> `0x01620820` -> `rsi+0x28` (in the 6-slot vehicle stat/upgrade switch alongside `CHASSIS` `0xD418625E`) |
| `0x8DE64860` | `0x0162063A` -> `0x04E682E0` -> `0x01620820` -> `rsi+0x2C` (same 6-slot switch) |
| `0x138DFF3F` | `0x01620618` -> `0x04E682E0` -> `0x01620820` -> `rsi+0x30` (same 6-slot switch) |
| `0x6DE8311A` | `0x0162060D` -> `0x04E682E0` -> `0x01620820` -> `rsi+0x34` (same 6-slot switch) |
| `0xE68E11F7` | `0x01620602` -> `0x04E682E0` -> `0x01620820` -> `rsi+0x38` (same 6-slot switch) |
| `0x2FBB0D9A` | `0x009F0AE7` -> `0x03D1ED80` (`FindModItemHashInSlot` on `modComp+0x304/+0x308`) |
| `0xA352D2D2` | `0x009F0B37` -> `0x03D1ED80` (`FindModItemHashInSlot` on `modComp+0x304/+0x308`) |

> **Exclusions Verified NOT to Be Vehicle Mod Items:**
> - `0x092E13C0..0x092E1414` (22 hashes initialized from `.rdata:0x06173480..0x061734CF`) are **vehicle bone/fragment hashes** passed to `0x00E43150([archetype+0x58], [archetype+0x84], hash)` at `0x055C61E0`, NOT `CVehicleModComponent` items.
> - `0x0006E7F0` callers (`0x1324C9DA` `ENGINE`, `0x5BD0C3D1` `RUDDER`, etc.) resolve vehicle physics/hierarchy components (`0x04DB7B80` -> `0x00252C30`), NOT mod slots.
> - Performance/cosmetic shop items (armor, turbo, brakes, engine tunes, exhausts, spoilers, wheels, sirens, paints, liveries) are data-driven inside the runtime RPF item database (`g_ModKitCatalog` / `g_ModItemCatalog`) rather than hardcoded in `.text` — enumerate them dynamically at runtime using Section 2.6!

### 2.6 Runtime Enumeration of Installed & Available Vehicle Mods (C++20)

```cpp
// Crash-safe C++20 Runtime Vehicle Mod Enumerator for GTA VI 1.0.2.1
// Reads CVehicleModComponent + g_ModKitCatalog (0x0A922F20) + g_ModItemCatalog (0x0AB83EB8).

namespace gta6_mods {
    struct ModItemDesc {
        uint32_t itemHash;
        uint32_t slotHash;
        uint32_t categoryHash;
    };

    inline void* ResolveCatalogEntry(uintptr_t dbBase, uint32_t offset) {
        return offset ? reinterpret_cast<void*>(dbBase + offset) : nullptr;
    }

    inline void* FindInCatalogU32(uintptr_t gameBase, uintptr_t catalogGlobalRva, uint32_t keyHash) {
        const auto* cat = *reinterpret_cast<const uint8_t* const*>(gameBase + catalogGlobalRva);
        const uintptr_t dbBase = *reinterpret_cast<const uintptr_t*>(gameBase + 0x0AB83EC0);
        if (!cat || !dbBase || !keyHash) return nullptr;

        const uint32_t count = *reinterpret_cast<const uint32_t*>(cat + 0x14);
        const auto* offsets  = *reinterpret_cast<const uint32_t* const*>(cat + 0x18);
        if (!count || !offsets) return nullptr;

        const bool useBinSearch = (cat[0x20] == 1 && cat[0x21] != 1);
        if (useBinSearch) {
            uint32_t lo = 0, hi = count;
            while (lo < hi) {
                uint32_t mid = lo + ((hi - lo) >> 1);
                auto* e = static_cast<uint8_t*>(ResolveCatalogEntry(dbBase, offsets[mid]));
                if (!e) break;
                uint32_t k = *reinterpret_cast<const uint32_t*>(e + 0x20);
                if (k == keyHash) return (e[0x19] == 1) ? e : nullptr;
                if (k < keyHash) lo = mid + 1; else hi = mid;
            }
        }
        for (uint32_t i = 0; i < count; ++i) {
            auto* e = static_cast<uint8_t*>(ResolveCatalogEntry(dbBase, offsets[i]));
            if (e && *reinterpret_cast<const uint32_t*>(e + 0x20) == keyHash)
                return (e[0x19] == 1) ? e : nullptr;
        }
        return nullptr;
    }

    inline ModItemDesc ReadModItem(const uint8_t* item) {
        ModItemDesc d{};
        d.itemHash = *reinterpret_cast<const uint32_t*>(item + 0x20);
        if (const auto* meta = *reinterpret_cast<const uint8_t* const*>(item + 0x10)) {
            d.slotHash     = *reinterpret_cast<const uint32_t*>(meta + 0x0C);
            d.categoryHash = *reinterpret_cast<const uint32_t*>(meta + 0x18);
        }
        return d;
    }

    // 1) Enumerate ALL currently installed mods on a vehicle (via CVehicleECS_C1E @ 0x04E68150)
    inline std::vector<ModItemDesc> GetInstalledVehicleMods(uintptr_t gameBase, uintptr_t vehPtr) {
        std::vector<ModItemDesc> out;
        using GetModCompFn = uint8_t*(*)(uint32_t ecsHandle);
        auto getModComp = reinterpret_cast<GetModCompFn>(gameBase + 0x04E68150);

        const uint32_t ecsHandle = *reinterpret_cast<const uint32_t*>(vehPtr + 0x9C);
        const uint8_t* modComp = getModComp(ecsHandle);
        if (!modComp) return out;

        const uint32_t count = *reinterpret_cast<const uint32_t*>(modComp + 0x304);
        const auto* items    = *reinterpret_cast<const uint8_t* const* const*>(modComp + 0x308);
        if (!items || count > 512) return out;

        out.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            if (items[i]) out.push_back(ReadModItem(items[i]));
        }
        return out;
    }

    // 2) Enumerate ALL available slots & mod items for a vehicle's fitted mod kit (g_ModKitCatalog @ 0x0A922F20)
    inline void EnumerateAvailableVehicleMods(
        uintptr_t gameBase,
        uintptr_t vehPtr,
        std::vector<uint32_t>& outSlotHashes,
        std::vector<ModItemDesc>& outAvailableItems)
    {
        using GetModCompFn = uint8_t*(*)(uint32_t ecsHandle);
        auto getModComp = reinterpret_cast<GetModCompFn>(gameBase + 0x04E68150);

        const uint32_t ecsHandle = *reinterpret_cast<const uint32_t*>(vehPtr + 0x9C);
        const uint8_t* modComp = getModComp(ecsHandle);
        if (!modComp) return;

        const uint32_t kitHash = *reinterpret_cast<const uint32_t*>(modComp + 0x2E0);
        const auto* kit = static_cast<const uint8_t*>(FindInCatalogU32(gameBase, 0x0A922F20, kitHash));
        if (!kit) return;

        const uint32_t groupCount = *reinterpret_cast<const uint32_t*>(kit + 0x4C);
        const auto* groups = *reinterpret_cast<const uint8_t* const* const*>(kit + 0x50);
        if (!groups || groupCount > 256) return;

        for (uint32_t g = 0; g < groupCount; ++g) {
            const uint8_t* grp = groups[g];
            if (!grp) continue;

            // Group slots: *(void**)(grp + 0x10) + 0x10 (0x0073B020)
            if (const auto* slotHolder = *reinterpret_cast<const uint8_t* const*>(grp + 0x10)) {
                const uint32_t slotCnt = *reinterpret_cast<const uint32_t*>(slotHolder + 0x14);
                const auto* slots      = *reinterpret_cast<const uint32_t* const*>(slotHolder + 0x18);
                if (slots && slotCnt <= 256) {
                    for (uint32_t s = 0; s < slotCnt; ++s) outSlotHashes.push_back(slots[s]);
                }
            }

            // Group mod items: grp + 0x28 (0x009672D0)
            const uint32_t itemCnt = *reinterpret_cast<const uint32_t*>(grp + 0x2C);
            const auto* items      = *reinterpret_cast<const uint8_t* const* const*>(grp + 0x30);
            if (items && itemCnt <= 1024) {
                for (uint32_t i = 0; i < itemCnt; ++i) {
                    if (items[i]) outAvailableItems.push_back(ReadModItem(items[i]));
                }
            }
        }
    }
}
```

### 2.7 Custom Full Kits (In Game)

Kits added with `VISE::_VEHICLE_KIT_ADD` ([vehicle-kits.md](../vehicle-kits.md)), five of them for `emerus` at shop type 2.

| Date | Seen | How |
| :--- | :--- | :--- |
| 2026-12-23 | The shop lists all five with their names and prices, a kit can be bought, and the car then has its look. | seen on screen |
| 2026-12-23 | A bought kit still shows as applied after leaving the shop and coming back, once parts for the eight slots the game resets are left out of it (`0x75939B79`, `0xFDE34AD2`, `0x2A69584D`, `0x542B6530`, `0x369585AA`, `0x2C29EA96`, `0x082BEB2B`, `0x18824E6B`). With them it shows as not applied. | seen on screen; the car's parts read with `_GET_MOD_ITEMS_ON_VEHICLE` |
| 2026-12-23 | Adding a kit again with other parts changes the kit on sale, without a restart. | seen on screen |

---

## 3. Spawnable `1.0.2.1` Ped Model Discovery & Dynamic Catalog Enumeration

### 3.1 Static Binary Audit (`game_scarlett_master.exe`)

An exhaustive scan of `.rdata`, `.data`, and `.text` (checking `CModelInfo::GetBaseModelInfoFromHashKey` `0x000BF810` callers, `[CBaseModelInfo+0x60]` `cmp` sites, `0x04F66800(5, ...)` MurmurHash3-64 callers, and PSO `0x01293BE0` `initHashValue` defaults) confirms:
1. **Zero** plaintext ped model lists (`a_c_*`, `a_m_*`, `a_f_*`, `s_m_*`, `g_m_*`, `mp_m_*`, `player_*`) exist in the stripped `master` executable. All ambient, mission, animal, and online ped archetypes reside in RPF metadata and are loaded into `CModelInfo` at runtime.
2. **Legacy GTA V False Positives Excluded:** `player_zero` (`0xC2EF4E3028B7EF11`), `player_one` (`0x0D55AC9A19F4487A`), `player_two` (`0x86537EC76F8A2C28`), and `player_three` (`0xB0B9B0861AB8A109`) exist **only** in legacy `audSpeech` audio-bank tables (`.rdata:0x0615EE00..0x0615EE18` -> `0x099FC740..0x099FC758`, checked at `0x00AD6C61..0x00AD6C9A`) and are invalid for GTA VI spawning. `a_m_y_skater_01` (`0xC1C46677`) at `.text:0x0480758B` is raw `ja +0x66; vucomiss xmm4, xmm14` opcode bytes.

#### Verified Genuine `1.0.2.1` Binary Ped & Protagonist Model Hashes

| Identifier / Label | 64-bit `MurmurHash3` (`0x04F66DE0`) | 32-bit `JOAAT` | Kind | Binary Proof (`game_scarlett_master.exe`) |
| :--- | :--- | :--- | :--- | :--- |
| **`protagonist_model_a`** *(uncracked name)* | **`0x6B13B6B43F959856`** | *(n/a)* | **NEW: Hardcoded Protagonist/Player `CBaseModelInfo+0x60` Hash** | Predicate `0x00051B90` (**60 callers**) + **15** inlined `[mi+0x60]` comparisons; explicitly paired with `joaat32("jason")` (`0x257E5BAC`) & `joaat32("lucia")` (`0x2FE5AF54`) in `0x00E8D610` & `0x0150A5E0`; float tuning `0.1f` (`0x05FC7020`) at `0x0141B2EE` |
| **`protagonist_model_b`** *(uncracked name)* | **`0xFBF1DAE41545B75D`** | *(n/a)* | **NEW: Hardcoded Protagonist/Player `CBaseModelInfo+0x60` Hash** | Predicate `0x00051B90` (**60 callers**) + **13** inlined `[mi+0x60]` comparisons; explicitly paired with `joaat32("jason")` & `joaat32("lucia")` in `0x00E8D610` & `0x0150A5E0`; float tuning `0.8f` (`0x05FC6F8C`) at `0x0141B2DF` |
| `player_jason` | `0xB7431D4F0C0A634F` | `0x072B3FF4` | Protagonist `PersChar` key (`0xC0000003`) | `0x00A28898`, `0x0284858E`, `0x03316B0F`; query live ped model hash at runtime via `PERSCHAR::_GET_PERSCHAR_MODEL_NAME(0x072B3FF4)` |
| `player_lucia` | `0xA6B910D64A400959` | `0xD058819F` | Protagonist `PersChar` key (`0xC0000002`) | `0x00A288AA`, `0x0284858E`, `0x03316B16`; query live ped model hash at runtime via `PERSCHAR::_GET_PERSCHAR_MODEL_NAME(0xD058819F)` |
| `a_c_alligator_01` | `0xE16499EB1B7A6734` | `0x8F361781` | Wildlife ped model (PSO default) | `0x05B1D3E0` -> `0x01293BE0` (`initHashValue` 64-bit MM3 default) |
| `a_c_sharktiger` | `0xD5F0871D393437EF` | `0x06C3F072` | Wildlife ped model (PSO default) | `0x059C54EC` & `0x05DA1A90` -> `0x01293BE0` (`initHashValue` 32-bit JOAAT default) |

> **Pro tip for live console verification:** Calling `PERSCHAR::_GET_PERSCHAR_MODEL_NAME(0x072B3FF4)` (Jason) and `PERSCHAR::_GET_PERSCHAR_MODEL_NAME(0xD058819F)` (Lucia) returns the exact 64-bit `CBaseModelInfo::m_modelHash` for each protagonist (expected to confirm which of `0x6B13B6B43F959856` / `0xFBF1DAE41545B75D` maps to Jason vs. Lucia or MP Freemode Male/Female).

### 3.2 Dynamic Runtime Enumeration of ALL Loaded Ped Models (`1.0.2.1`)

`STREAMING::IS_MODEL_A_PED` (`0x292E82253C0F6216` @ `0x044604E0` -> `0x020F31C0`) calls `CModelInfo::GetBaseModelInfoFromHashKey(u64 modelHash, nullptr, 0)` (`0x000BF810`) and returns:

```cpp
(*(const uint8_t*)(modelInfo + 0x99) & 0x07) == 6  // MI_TYPE_PED == 6 (MI_TYPE_VEHICLE == 5)
```

There are **two complementary runtime stores** in `game_scarlett_master.exe` for enumerating every ped model dynamically in-game:

#### Method 1 (Primary — Complete): `CModelInfo` Global Slot Store (`0x076D5C98..0x076D5CD4`)

Verified in `CModelInfo::GetByIndex` (`0x04E929D0`), `CModelInfo::GetBaseModelInfoFromHashKey` (`0x000BF810`), `GetMaxModelSlots` (`0x026777A0`), and the slot loop at `0x01DCFE98`:

| Global RVA | Type | Meaning |
| :--- | :--- | :--- |
| `0x076D5C98` | `uintptr_t` | `slotArrayBase` (`CBaseModelInfo*` table base; entry at `slotArrayBase + (size_t)slot * slotStride`) |
| `0x076D5CA0` | `uint32_t` | `slotStride` (bytes per slot in `slotArrayBase`) |
| `0x076D5CA8` | `uint32_t` | `maxSlots` (`GetMaxModelSlots()` @ `0x026777A0`) |
| `0x076D5CC0` | `const uint8_t*` | `occupiedBitmap` (slot `i` occupied iff `(occupiedBitmap[i >> 3] >> (i & 7)) & 1`) |
| `0x076D5CD0` | `Bucket[bucketCount]` | Hash buckets (`stride 0x58`; `bucket + 0x08` has `+0x04 u32 count`, `+0x08 u64* hashes`, `+0x18 u32* modelIndices`) |
| `0x076D5CD4` | `uint32_t` | `bucketCount` |

#### Method 2 (Catalog-Filtered): `g_ModelMetadataCatalog` (`0x0A922F30`) + `g_ItemDatabaseBase` (`0x0AB83EC0`)

Iterates every entry in the `CItemCatalogIndex` at `*(uintptr_t*)(gameBase + 0x0A922F30)` (`count` at `+0x14`, `u32* offsets` at `+0x18`, `entry = g_ItemDatabaseBase + off`, `entry+0x19 == 1`, `u64 modelHash = *(u64*)(entry + 0x20)`), and filters each `modelHash` through `CModelInfo::GetBaseModelInfoFromHashKey` (`0x000BF810`) + `MI_TYPE_PED == 6` (or `STREAMING::IS_MODEL_A_PED` `0x292E82253C0F6216`).

#### Verified C++20 Dynamic Ped Model Enumerator (SEH-Ready)

```cpp
// Enumerates EVERY loaded ped model (MI_TYPE_PED == 6) in GTA VI 1.0.2.1 dynamically at runtime.
// Wrap in __try/__except when running on a non-main thread.

namespace gta6_peds {
    struct LoadedPedModel {
        uint32_t slotIndex;
        uint64_t modelHash;     // 64-bit MurmurHash3 (CBaseModelInfo + 0x60)
        uint32_t displayHash;   // optional JOAAT32 / metadata field if non-zero
    };

    // Method 1: Direct CModelInfo slot walk (fastest, complete coverage of all registered ped archetypes)
    inline std::vector<LoadedPedModel> EnumerateAllLoadedPedModels(uintptr_t gameBase) {
        std::vector<LoadedPedModel> peds;

        const uintptr_t slotBase  = *reinterpret_cast<const uintptr_t*>(gameBase + 0x076D5C98);
        const uint32_t  stride    = *reinterpret_cast<const uint32_t*>(gameBase + 0x076D5CA0);
        const uint32_t  maxSlots  = *reinterpret_cast<const uint32_t*>(gameBase + 0x076D5CA8);
        const auto*     bitmap    = *reinterpret_cast<const uint8_t* const*>(gameBase + 0x076D5CC0);

        if (!slotBase || !stride || !bitmap || maxSlots == 0 || maxSlots > 0x3FFFFFu)
            return peds;

        for (uint32_t slot = 0; slot < maxSlots; ++slot) {
            if (((bitmap[slot >> 3] >> (slot & 7)) & 1u) == 0)
                continue;

            const auto* info = *reinterpret_cast<const uint8_t* const*>(
                slotBase + static_cast<size_t>(slot) * stride);
            if (!info) continue;

            // MI_TYPE_PED == 6 (verified in STREAMING::IS_MODEL_A_PED @ 0x020F31C0)
            if ((info[0x99] & 0x07u) != 6u)
                continue;

            const uint64_t modelHash = *reinterpret_cast<const uint64_t*>(info + 0x60);
            if (modelHash != 0) {
                peds.push_back({ slot, modelHash, 0u });
            }
        }
        return peds;
    }

    // Method 2: Walk g_ModelMetadataCatalog (0x0A922F30) and filter via CModelInfo (0x000BF810)
    inline std::vector<uint64_t> EnumerateCatalogPedModels(uintptr_t gameBase) {
        std::vector<uint64_t> out;
        using GetBmiFn = const uint8_t*(*)(uint64_t modelHash, uint32_t* outIndex, uint8_t flag);
        auto getBmi = reinterpret_cast<GetBmiFn>(gameBase + 0x000BF810);

        const auto* cat        = *reinterpret_cast<const uint8_t* const*>(gameBase + 0x0A922F30);
        const uintptr_t dbBase = *reinterpret_cast<const uintptr_t*>(gameBase + 0x0AB83EC0);
        if (!cat || !dbBase) return out;

        const uint32_t count = *reinterpret_cast<const uint32_t*>(cat + 0x14);
        const auto* offsets  = *reinterpret_cast<const uint32_t* const*>(cat + 0x18);
        if (!offsets || count > 0x40000u) return out;

        for (uint32_t i = 0; i < count; ++i) {
            if (!offsets[i]) continue;
            const auto* entry = reinterpret_cast<const uint8_t*>(dbBase + offsets[i]);
            if (entry[0x19] != 1) continue;

            const uint64_t modelHash = *reinterpret_cast<const uint64_t*>(entry + 0x20);
            if (!modelHash) continue;

            const uint8_t* info = getBmi(modelHash, nullptr, 0);
            if (info && (info[0x99] & 0x07u) == 6u) {
                out.push_back(modelHash);
            }
        }
        return out;
    }
}
```
