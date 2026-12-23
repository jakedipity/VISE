# Game function hooks (C ABI 1.6)

A plugin can put its own function in front of a function of the game: the game calls the plugin's function (the *detour*) instead, and the detour decides whether and how to call the original. This is how a plugin changes behaviour that no native reaches, such as a camera update or a damage calculation.

Hooks are part of the host table since ABI 1.6 (`register_hook` / `unregister_hook`, `"hooks"` capability). They work on Windows x64, in a core that runs inside the game it matched. The offline test host and the Linux build report no `"hooks"` capability.

## A hook from start to finish

```cpp
#include <vise.hpp>

namespace {

vise::Host g_host(nullptr);
vise_handle_t g_hook{};

// The function as the game declares it. Get this wrong and the game crashes.
using UpdateFn = void(void* self, float dt);
UpdateFn* g_original = nullptr;

void on_update(void* self, float dt)
{
    g_original(self, dt * 0.5f); // run the game's own code at half speed
}

// Where the function is, as an offset from the start of the game image,
// and the bytes it starts with in the build this plugin was made for.
constexpr uint64_t update_rva = 0x1234560;
constexpr uint8_t update_start[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57};

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto st = api.check(); st != VISE_OK)
        return st;
    if (!api.has_hooks())
        return VISE_ERR_NOT_SUPPORTED;
    if (const auto st = vise::fill_info(info, "half-speed", "1.0.0", "YourName"); st != VISE_OK)
        return st;
    if (const auto st = api.register_hook(update_rva, &on_update, &g_original, &g_hook,
                                          update_start);
        st != VISE_OK)
        return st;
    g_host = api;
    return VISE_OK;
}
```

A complete plugin is in [`examples/cpp-hook-mod`](../examples/cpp-hook-mod/README.md).

In C, fill a `vise_hook_desc_v1` (`size`, `target_rva`, `detour`, and optionally `original`, `expected`, `expected_len`; `flags` and `reserved` stay 0) and call `host->register_hook(host->ctx, &desc, &handle)`.

- **`target_rva`** is the function's offset from the game image base, the same number a disassembler shows once you subtract the image base. A plugin that finds the function at run time subtracts `base_address` from `target_image()`. No pointer into the game crosses the plugin boundary, and a hook cannot be placed outside the game image.
- **`original`** receives an address with the function's own signature that runs it as it was. It is written before the hook goes live, so the detour can use it from its very first call. It stays valid for the life of the process, also after the hook is removed.
- **`expected`** (up to 32 bytes) is the plugin's guard against a different game build: registration fails with `VISE_ERR_NOT_FOUND` unless the function starts with exactly those bytes. Use it. An offset from one build is some other code in the next.

`unregister_hook(handle)` puts the function back. VISE also removes a plugin's hooks by itself when the plugin is shut down, hot-reloaded or quarantined after a fault, before `vise_plugin_shutdown` runs. A hook that cannot be taken out then (something else has patched over it) stays in place, but VISE points it at the original function, so no new call enters the stopped plugin's detour. The log says so.

## What a detour has to respect

- **Its signature is the game's.** Same arguments, same return type, same calling convention (on x64 there is only one). VISE passes every register and the stack through untouched.
- **It runs on the game's thread,** whichever one calls the function: often not the script thread. Natives (`invoke_native`) only work on the script tick thread, so a detour on another thread must not call them. Hand the work to a tick callback instead.
- **It is not fault-guarded.** A crash in a tick callback quarantines the plugin; a crash in a detour is a crash of the game.
- **It can be called again while it runs,** from another thread or through the original if the function is recursive.
- **It may outlive the hook.** A call that is already inside the detour when the hook is removed finishes there. When a plugin stops, keep alive whatever its detours use; do not free it in `vise_plugin_shutdown` if a game thread may still be reading it.

Because a game thread may still be inside a detour at any time, VISE never unloads a plugin module that has registered a hook, even once the plugin is stopped. Hot reload still works: the new copy loads beside the old one.

Many natives answer with a script array. A detour can change its items but not how many there are: [`replace_script_array`](abi.md) (ABI 1.11) puts an array of another length in its place.

## Which functions can be hooked

VISE overwrites the first five bytes of the function with a jump and moves the instructions under it to a *trampoline*, which `original` points at. It reads the instructions itself, so the plugin gives no lengths. Jumps, calls and RIP-relative operands among the moved instructions are rewritten to mean the same thing from their new place.

Registration is refused with `VISE_ERR_NOT_SUPPORTED`, and the log says why, when:

- the function **starts with a jump**: it is a thunk, or another tool has already hooked it. Hook the function the jump goes to;
- its first instructions contain something VISE does not move (`loop`, `jrcxz`, an instruction it does not know) or branch back into the function's own first bytes;
- it is **shorter than five bytes** and other code follows directly (a short function followed by padding is fine);
- its first five bytes do not lie in one 8-byte aligned word. Functions compiled for x64 start on a 16-byte boundary, so this only concerns addresses that are not function starts.

Only one hook can sit on a function at a time: a second registration returns `VISE_ERR_ALREADY_REGISTERED`, whichever plugin asks. Do not hook a function VISE itself hooks. A core has room for 128 hooks.

One thing VISE cannot check: code elsewhere in the function that jumps back into bytes 1 to 4 of it. A jump back to the very first byte still works, and goes through the detour again.

## Status codes

| Status | Meaning |
| :--- | :--- |
| `VISE_OK` | The hook is live. |
| `VISE_ERR_INVALID_ARG` | A bad descriptor, an offset outside the game image, or a target or detour that is not executable memory. |
| `VISE_ERR_NOT_FOUND` | `register_hook`: the function does not start with the `expected` bytes. `unregister_hook`: no such hook of this plugin. |
| `VISE_ERR_NOT_SUPPORTED` | No `"hooks"` capability, or a function that cannot be hooked (see above). |
| `VISE_ERR_ALREADY_REGISTERED` | A plugin already hooks this function. |
| `VISE_ERR_OUT_OF_MEMORY` | All 128 hooks are in use, or there is no free memory within 2 GB of the function. |
| `VISE_ERR_UNAVAILABLE` | The function could not be patched or restored at this moment (a thread was inside the five bytes, or something else has written over the hook). Try again later. On `unregister_hook` the hook stays in place and the handle stays valid. |

## How the patch is made

The other threads of the process are suspended while the jump is written, nothing is written while one of them is inside the five bytes, and the bytes are checked once more and swapped in one atomic step. Removal works the same way and only restores the function while it still holds VISE's own jump: if another tool has hooked the function on top, VISE leaves it alone and reports `VISE_ERR_UNAVAILABLE`. The trampoline and the small stub that leads to the detour are never freed.

Stopping every thread takes a moment (tens of milliseconds in a process with many threads), for each hook and again for its removal. Register hooks once, when the plugin starts, not while the game is busy.
