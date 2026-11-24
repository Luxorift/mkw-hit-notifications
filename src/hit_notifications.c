// Hit Notifications Everywhere: the native battle notices "¡TOMA!" and "¡AY!" in every race mode.
// MKW Recomp plugin (API 1+). Mario Kart World 1.8.0 only; every code word and vtable slot it relies on is checked
// before a hook is installed, and the plugin stays inert (with a notice) when anything differs.
//
// How it works (see docs/viabilidad.md):
// - The kart update (virtual, main+0x1dede0) runs for every kart in every mode. After it, the kart's reaction
//   component says whether a reaction (spin, tumble...) runs and which racer caused it. A new reaction with an
//   attacker is a hit (hn_events.c).
// - Each local player's race HUD holds a UIControlRaceItemHit ("¡TOMA!") and a UIControlRaceItemDamaged ("¡AY!").
//   Before their per-frame update, the plugin fills the same fields the game's battle message fills (pending flag,
//   victim, attacker). The game's own state machine then shows the notice with the racer's portrait, localized name,
//   animations and sound, and checks again that the racer is the panel's own.
// - While a battle rule runs, the plugin does nothing: the game shows its own notices there.
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>

#include "mkw_plugin.h"
#include "hn_events.h"
#include "hn_sigs_180.h"

#define HN_VERSION "0.1.0"

static const MkwPluginApi *api;
static uint64_t main_base;
static int verbose;

// ---- guest memory helpers
static int readable(uint64_t a) { return a > 0x10000 && a < 0x0001000000000000ull; }
static uint64_t rd64(uint64_t a) { uint64_t v; memcpy(&v, mkw_guest_ptr(a), 8); return v; }
static int32_t rd32(uint64_t a) { int32_t v; memcpy(&v, mkw_guest_ptr(a), 4); return v; }
static uint8_t rd8(uint64_t a) { return *(volatile uint8_t *)mkw_guest_ptr(a); }
static void wr32(uint64_t a, int32_t v) { memcpy(mkw_guest_ptr(a), &v, 4); }
static void wr8(uint64_t a, uint8_t v) { *(volatile uint8_t *)mkw_guest_ptr(a) = v; }
static uint64_t ptr_at(uint64_t a) { return readable(a) && !(a & 7) ? rd64(a) : 0; }

// ---- shared state (kart updates and notice updates run on several game threads)
static HnState hits;
static atomic_flag hits_lock = ATOMIC_FLAG_INIT;
static void lock(void) { while (atomic_flag_test_and_set_explicit(&hits_lock, memory_order_acquire)) YieldProcessor(); }
static void unlock(void) { atomic_flag_clear_explicit(&hits_lock, memory_order_release); }

static atomic_ullong battle_seen_ms;   // last time a battle rule updated
static int in_battle(uint64_t now) { return now - atomic_load(&battle_seen_ms) < 1000; }

typedef struct { uint64_t ctrl; HnCursor cursor; } Notice;
static Notice notices[16];
static int nnotices;

// ---- game layout (Mario Kart World 1.8.0)
enum {
    KART_OF_UPDATER = 0x48, SIM_HOLDER = 0x88, SIM = 0x160, SIM_OWNER = 0x10, SIM_KART = 0x18, OWNER_RACER = 0x10,
    KART_REACTION = 0x150, REACTION_TYPE = 0x20, REACTION_ATTACKER = 0x28,
    CTRL_LAYOUT = 0x48, LAYOUT_PART = 8, PART_ACTIVE = 0x4c, CTRL_PANEL_PLAYER_SLOT = 0x98,
    HIT_VICTIM = 0x278, HIT_PENDING = 0x27c, HIT_ATTACKER = 0x280,
    DMG_ATTACKER = 0x280, DMG_PENDING = 0x284, DMG_VICTIM = 0x288,
    FN_PANEL_RACER = 0x4e9e60,
};

// ---- hit detection: after each kart update
static void kart_update(MkwCpu *c)
{
    uint64_t updater = c->x[0];
    api->call_original(c);
    uint64_t kart = ptr_at(updater + KART_OF_UPDATER);
    uint64_t holder = ptr_at(kart + SIM_HOLDER);
    uint64_t sim = ptr_at(holder + SIM);
    uint64_t owner = ptr_at(sim + SIM_OWNER);
    uint64_t body = ptr_at(sim + SIM_KART);
    uint64_t reaction = ptr_at(body + KART_REACTION);
    if (!owner || !reaction) return;
    int32_t victim = rd32(owner + OWNER_RACER);
    int32_t type = rd32(reaction + REACTION_TYPE);
    int32_t attacker = rd32(reaction + REACTION_ATTACKER);
    uint64_t now = GetTickCount64();
    lock();
    int added = hn_observe(&hits, reaction, victim, type, attacker, now);
    unlock();
    if (added && verbose) api->log("hit: racer %d hit by racer %d (reaction %d)", victim, attacker, type);
}

static void battle_rule_update(MkwCpu *c)
{
    atomic_store(&battle_seen_ms, GetTickCount64());
    api->call_original(c);
}

// ---- delivery: before each notice control's per-frame update
static int32_t panel_racer(MkwCpu *c, uint64_t ctrl)
{
    uint64_t saved[8];
    memcpy(saved, c->x, sizeof saved);
    uint64_t vtable = rd64(ctrl);
    uint64_t player = api->call(c, rd64(vtable + CTRL_PANEL_PLAYER_SLOT), 1, ctrl) & 0xffffffffu;
    uint64_t racer = api->call(c, main_base + FN_PANEL_RACER, 3, (uint64_t)0, player, (uint64_t)0);
    memcpy(c->x, saved, sizeof saved);
    if (!readable(racer) || (racer & 3)) return -1;
    return rd32(racer);
}

static void deliver(MkwCpu *c, int toma)
{
    uint64_t ctrl = c->x[0];
    uint64_t now = GetTickCount64();
    if (!readable(ctrl) || (ctrl & 7) || in_battle(now)) return;
    uint64_t part = ptr_at(ptr_at(ctrl + CTRL_LAYOUT) + LAYOUT_PART);
    if (!part || rd8(part + PART_ACTIVE) != 1) return;

    lock();
    Notice *n = NULL;
    for (int i = 0; i < nnotices; ++i) if (notices[i].ctrl == ctrl) n = &notices[i];
    if (!n) {
        if (nnotices == 16) nnotices = 0;   // HUD rebuilt many times: forget old controls
        n = &notices[nnotices++];
        n->ctrl = ctrl;
        hn_cursor_reset(&n->cursor, &hits);
    }
    int any = hits.count != n->cursor.seen;
    unlock();
    if (!any) return;

    int32_t me = panel_racer(c, ctrl);   // guest call: outside the lock
    HnHit hit;
    lock();
    int got = hn_take(&hits, &n->cursor, toma, me, now, &hit);
    unlock();
    if (!got) return;
    if (toma) {
        wr32(ctrl + HIT_VICTIM, hit.victim);
        wr32(ctrl + HIT_ATTACKER, hit.attacker);
        atomic_thread_fence(memory_order_release);
        wr8(ctrl + HIT_PENDING, 1);
    } else {
        wr32(ctrl + DMG_ATTACKER, hit.attacker);
        wr32(ctrl + DMG_VICTIM, hit.victim);
        atomic_thread_fence(memory_order_release);
        wr8(ctrl + DMG_PENDING, 1);
    }
    if (verbose) api->log("notice: %s racer %d -> racer %d (panel racer %d)", toma ? "TOMA" : "AY", hit.attacker,
                          hit.victim, me);
}

static void toma_update(MkwCpu *c) { deliver(c, 1); api->call_original(c); }
static void ay_update(MkwCpu *c) { deliver(c, 0); api->call_original(c); }

// ---- install
static int mapped(uint64_t a, size_t n)
{
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery((const void *)(uintptr_t)a, &mi, sizeof mi) || mi.State != MEM_COMMIT) return 0;
    if (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return 0;
    return a + n <= (uint64_t)(uintptr_t)mi.BaseAddress + mi.RegionSize;
}

static int verify(void)
{
    for (size_t i = 0; i < sizeof hn_code_180 / sizeof hn_code_180[0]; ++i) {
        uint32_t w;
        if (!mapped(main_base + hn_code_180[i].offset, 4)) {
            api->log("hit-notifications: main+%x is not readable", hn_code_180[i].offset);
            return 0;
        }
        memcpy(&w, mkw_guest_ptr(main_base + hn_code_180[i].offset), 4);
        if (w != hn_code_180[i].word) {
            api->log("hit-notifications: code differs at main+%x (%08x, expected %08x)", hn_code_180[i].offset, w,
                     hn_code_180[i].word);
            return 0;
        }
    }
    for (size_t i = 0; i < sizeof hn_slots_180 / sizeof hn_slots_180[0]; ++i) {
        if (!mapped(main_base + hn_slots_180[i].slot, 8)) return 0;
        if (rd64(main_base + hn_slots_180[i].slot) != main_base + hn_slots_180[i].target) {
            api->log("hit-notifications: vtable slot main+%x differs", hn_slots_180[i].slot);
            return 0;
        }
    }
    return 1;
}

static void loaded(void *user)
{
    (void)user;
    main_base = api->module_base("main");
    if (!main_base || !verify()) {
        api->notice("Hit Notifications: this game build is not supported. The mod is off.", 10);
        return;
    }
    static const struct { uint32_t fn; MkwGuestFn hook; } hooks[] = {
        {0x1dede0, kart_update}, {0x3689b0, toma_update}, {0x4f7d90, ay_update},
        {0x23b6230, battle_rule_update}, {0x23b7ef0, battle_rule_update},
    };
    for (size_t i = 0; i < sizeof hooks / sizeof hooks[0]; ++i) {
        if (!api->override_address(main_base + hooks[i].fn, hooks[i].hook)) {
            // Overrides installed so far only add notices; the game stays playable without the rest.
            api->log("hit-notifications: hook refused at main+%x", hooks[i].fn);
            api->notice("Hit Notifications could not start. The mod is off.", 10);
            return;
        }
    }
    api->log("hit-notifications %s: active for Mario Kart World %s (mkw-recomp %s)", HN_VERSION, api->game_version,
             api->port_version);
}

MKW_PLUGIN_EXPORT int mkw_plugin_init(const MkwPluginApi *runtime, uint32_t version, const char **message)
{
    if (version < 1 || runtime->size < offsetof(MkwPluginApi, notice) + sizeof runtime->notice) {
        *message = "Hit Notifications needs a newer MKW Recomp.";
        return 1;
    }
    if (!runtime->game_version || strcmp(runtime->game_version, "1.8.0")) {
        *message = "Hit Notifications needs Mario Kart World 1.8.0.";
        return 1;
    }
    api = runtime;
    hn_reset(&hits);
    // MKW_HIT_NOTIFICATIONS_LOG=1 in the environment: one log line per hit and per notice shown.
    const char *v = getenv("MKW_HIT_NOTIFICATIONS_LOG");
    verbose = v && *v == '1';
    api->on_game_loaded(loaded, NULL);
    return 0;
}
