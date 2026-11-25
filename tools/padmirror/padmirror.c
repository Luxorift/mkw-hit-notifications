// Test-only mod (never shipped): players 2 to 4 also press what player 1 presses, so the harness's single scripted
// controller drives every virtual pad (MKW_VIRTUAL_PADS) of a split-screen test.
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include "mkw_plugin.h"

// Routing for per-player settings (stick clicks, unused in menus): while player 1 holds RCLICK, its other buttons go only to players 2-4; while it
// holds LCLICK they stay with player 1 only. The clicks themselves are never forwarded.
static atomic_ullong p1;
static void filter(MkwPad *pad, void *user)
{
    (void)user;
    const uint64_t zl = 1ull << MKW_PAD_STICK_L, zr = 1ull << MKW_PAD_STICK_R;   // LCLICK: player 1 only, RCLICK: players 2-4 only
    if (pad->player == 0) {
        uint64_t b = pad->buttons;
        atomic_store(&p1, b);
        if (b & zr) pad->buttons = 0;
        else pad->buttons &= ~zl;
    } else if (pad->player < 4) {
        uint64_t b = atomic_load(&p1);
        if (!(b & zl)) pad->buttons |= b & ~(zl | zr);
    }
}

MKW_PLUGIN_EXPORT int mkw_plugin_init(const MkwPluginApi *api, uint32_t version, const char **message)
{
    if (version < 4 || api->size < offsetof(MkwPluginApi, input_filter) + sizeof api->input_filter) {
        *message = "pad-mirror needs plugin API 4";
        return 1;
    }
    if (!api->input_filter(filter, NULL)) { *message = "pad-mirror: filter refused"; return 1; }
    api->log("pad-mirror: players 2-4 follow player 1");
    return 0;
}
