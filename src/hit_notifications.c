// Hit Notifications Everywhere: the native battle notices "¡TOMA!" and "¡AY!" in every race mode.
// MKW Recomp plugin (API 1+). Mario Kart World 1.8.0 and 1.9.0, one profile of offsets each; every code word and
// vtable slot it relies on is checked before a hook is installed, and the plugin stays inert (with a notice) when
// the game version is another or anything differs. Offsets in comments are those of 1.8.0.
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
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>

#include "mkw_plugin.h"
#include "hn_events.h"
#include "hn_sigs_180.h"
#include "hn_sigs_190.h"

#define HN_VERSION "1.0.1"

// ---- per game version: the functions the plugin hooks or calls (main module offsets), and their signatures. The
// struct offsets below are the same in both versions: the signature windows include the code that uses them.
typedef struct {
    const char *game;
    const HnCodeWord *code; size_t ncode;
    const HnSlot *slots; size_t nslots;
    uint32_t kart_update, hit_calc, dmg_calc, battle_balloon, battle_coin, item_msg;
    uint32_t panel_racer, set_text, state_change, racer_list_handle, racer_list, racer_team, msg_int1, msg_int2;
    uint32_t gesso_slot, gesso_calc;   // Blooper research (HN_EXPERIMENTAL_BLOOPER), 1.8.0 only
    uint32_t design_db, icon_tex_vt;   // portraits: design table global, racer icon texture vtable
} HnProfile;
#define HN_N(a) (sizeof (a) / sizeof (a)[0])
static const HnProfile profiles[] = {
    {"1.8.0", hn_code_180, HN_N(hn_code_180), hn_slots_180, HN_N(hn_slots_180),
     0x1dede0, 0x3689b0, 0x4f7d90, 0x23b6230, 0x23b7ef0, 0xa7fb80,
     0x4e9e60, 0x3ea8c0, 0x584ac0, 0x8974a0, 0xc75dc0, 0x8f8b10, 0x773010, 0x774b40,
     0x35a4a50, 0x209f040, 0x36cdbd8, 0x34ddcc0},
    {"1.9.0", hn_code_190, HN_N(hn_code_190), hn_slots_190, HN_N(hn_slots_190),
     0x1e8e70, 0x434130, 0xc2b90, 0x23e4470, 0x23e6130, 0xaecd30,
     0x4d02c0, 0x5ecd00, 0x2d1a10, 0xbf350, 0xc3c9d0, 0x8e57d0, 0x77c210, 0x77de50,
     0, 0, 0x3700b78, 0x350fce8},
};
static const HnProfile *prof;
#define FN(f) (main_base + prof->f)

static const MkwPluginApi *api;
static uint64_t main_base;
static int verbose;
// development logs (level 2 and above) exist only in the HN_DEV build
#ifdef HN_DEV
#define DEV_LOG(n) (verbose > (n))
#else
#define DEV_LOG(n) 0
#endif

// ---- guest memory helpers
static int readable(uint64_t a) { return a > 0x10000 && a < 0x0001000000000000ull; }
static uint64_t rd64(uint64_t a) { uint64_t v; memcpy(&v, mkw_guest_ptr(a), 8); return v; }
static int32_t rd32(uint64_t a) { int32_t v; memcpy(&v, mkw_guest_ptr(a), 4); return v; }
static uint8_t rd8(uint64_t a) { return *(volatile uint8_t *)mkw_guest_ptr(a); }
static void wr32(uint64_t a, int32_t v) { memcpy(mkw_guest_ptr(a), &v, 4); }
static void wr64(uint64_t a, uint64_t v) { memcpy(mkw_guest_ptr(a), &v, 8); }
static void wr8(uint64_t a, uint8_t v) { *(volatile uint8_t *)mkw_guest_ptr(a) = v; }
static uint64_t ptr_at(uint64_t a) { return readable(a) && !(a & 7) ? rd64(a) : 0; }

// ---- shared state (kart updates and notice updates run on several game threads)
static HnState hits;
static atomic_flag hits_lock = ATOMIC_FLAG_INIT;
static void lock(void) { while (atomic_flag_test_and_set_explicit(&hits_lock, memory_order_acquire)) YieldProcessor(); }
static void unlock(void) { atomic_flag_clear_explicit(&hits_lock, memory_order_release); }

static atomic_ullong battle_seen_ms;   // last time a battle rule updated
static int in_battle(uint64_t now) { return now - atomic_load(&battle_seen_ms) < 1000; }


// ---- game layout (Mario Kart World 1.8.0 and 1.9.0)
enum {
    KART_OF_UPDATER = 0x48, SIM_HOLDER = 0x88, SIM = 0x160, SIM_OWNER = 0x10, SIM_KART = 0x18, OWNER_RACER = 0x10,
    KART_REACTION = 0x150, VM_ACTION = 0x158, ACTION_INK = 0x1ac, REACTION_TYPE = 0x20, REACTION_ATTACKER = 0x28,
    CTRL_LAYOUT = 0x48, LAYOUT_PART = 8, PART_ACTIVE = 0x4c, CTRL_PANEL_PLAYER_SLOT = 0x98,
    HIT_VICTIM = 0x278, HIT_PENDING = 0x27c, HIT_ATTACKER = 0x280,
    DMG_ATTACKER = 0x280, DMG_PENDING = 0x284, DMG_VICTIM = 0x288, DMG_SHOWN_SET = 0x2c4,
};

// ---- development only (MKW_HIT_NOTIFICATIONS_DEMO=1): a made-up hit every few seconds, alternating "¡TOMA!" and
// "¡AY!" for racer 0, to judge the layout quickly. Never evidence that hits are detected.
static int demo;   // number of local racers (0, 1, ...) the made-up hits go to
static const int32_t demo_me = 0;
static void demo_tick(uint64_t now)
{
    static uint64_t next;
    static int n;
    if (now < next) return;
    next = now + 4000;
    int32_t me = (n >> 1) % demo;
    int32_t other = 4 + (n % 11);
    lock();
    if (n++ & 1) hn_push(&hits, me, other, 1, now);
    else hn_push(&hits, other, me, 1, now);
    unlock();
}

// ---- item effects that are not hits: messages to each racer's item component (onMessage main+0xa7fb80)
//   0x0695388f (i)        at the race start: this component belongs to racer i
//   0x84e1afa3 (u)        to every racer: racer u used a lightning; the struck karts then start reaction 6 without an
//                         attacker, and u is never among them
//   0xcea3d908 (n, t)     to the user, right before 0x9e81adb6 (16, Boo): its Boo goes for racer t (-1: nobody to rob);
//                         racer t then receives 0x952e092b
//   0x9e81adb6 (type)     to the user: it used an item of that type (game::ItemObjType: 6 Thunder, 16 Teresa ...)
//   The Blooper's ink is not a reaction and no message names its victims: its user is known, its victims are not, so
//   it shows no notice (docs/fase-c.md).
enum { MSG_RACER = 0x0695388f, MSG_THUNDER = 0x84e1afa3, MSG_BOO_TARGET = 0xcea3d908, MSG_ITEM_USED = 0x9e81adb6 };
#define ITEM_TERESA 16
#define ITEM_GESSO 25
#define ITEM_KAMECK 22
static const char *const item_names[26] = {"none", "banana", "green shell", "red shell", "mushroom", "star",
    "lightning", "golden mushroom", "bob-omb", "spiny shell", "bullet bill", "coin shell", "feather", "fire flower",
    "coin", "super horn", "boo", "boomerang", "ice flower", "food", "mega mushroom", "crystal ball", "kamek",
    "coin box", "hammer", "blooper"};
static struct { int32_t item; uint64_t ms; } last_item[HN_MAX_RACERS];   // research: each racer's last item used
static struct { uint64_t comp; int32_t racer; int32_t boo_target; } comps[32];
static atomic_int thunder_user = -1;
static atomic_ullong thunder_ms;
static int research;
#ifdef HN_DEV
static int no_shown_fix;   // MKW_HIT_NOTIFICATIONS_NO_SHOWN_FIX=1: reproduce the 1.9.0 racer-0 portrait (before/after)
#endif

// Game code the plugin calls writes its results to guest memory only: never to the plugin's own (host) stack, which
// MKW Recomp 0.1.24 no longer lets guest code write. Out-parameters and strings go to scratch space taken from the
// guest stack for the length of one call: the stack pointer moves down by the scratch size (16-byte aligned), so the
// callee's own frame lies below it, and comes back afterwards.
static uint64_t scratch_take(MkwCpu *c, size_t n, uint64_t *saved_sp)
{
    *saved_sp = c->sp;
    c->sp = (c->sp - ((n + 15) & ~(uint64_t)15)) & ~(uint64_t)15;
    return c->sp;
}

static int msg_ints(MkwCpu *c, uint64_t msg, int n, int32_t *out)
{
    uint64_t saved[8], sp;
    memcpy(saved, c->x, sizeof saved);
    uint64_t g = scratch_take(c, 8, &sp);
    wr32(g, -1); wr32(g + 4, -1);
    int ok = n == 1 ? (int)(api->call(c, FN(msg_int1), 2, msg, g) & 1)
                    : (int)(api->call(c, FN(msg_int2), 3, msg, g, g + 4) & 1);
    out[0] = rd32(g); out[1] = n == 1 ? -1 : rd32(g + 4);
    c->sp = sp;
    memcpy(c->x, saved, sizeof saved);
    return ok;
}

static int comp_slot(uint64_t comp)
{
    for (int i = 0; i < 32; ++i) if (comps[i].comp == comp) return i;
    return -1;
}

static void item_msg(MkwCpu *c)
{
    uint64_t self = c->x[0], msg = c->x[1];
    if (readable(msg) && !(msg & 3)) {
        uint32_t hash = (uint32_t)rd32(msg + 4);
        int32_t v[2];
        if (hash == MSG_RACER && msg_ints(c, msg, 1, v) && v[0] >= 0 && v[0] < 32) {
            comps[v[0]].comp = self;
            comps[v[0]].racer = v[0];
            comps[v[0]].boo_target = -1;
        } else if (hash == MSG_THUNDER && msg_ints(c, msg, 1, v) && v[0] >= 0 && v[0] < HN_MAX_RACERS) {
            if (atomic_exchange(&thunder_user, v[0]) != v[0] || GetTickCount64() - atomic_load(&thunder_ms) > 1000)
                if (verbose) api->log("item: racer %d used a lightning", v[0]);
            atomic_store(&thunder_ms, GetTickCount64());
        } else if (hash == MSG_BOO_TARGET && msg_ints(c, msg, 2, v)) {
            int k = comp_slot(self);
            if (k >= 0) comps[k].boo_target = v[1];
        } else if (hash == MSG_ITEM_USED && msg_ints(c, msg, 1, v)) {
            int k = comp_slot(self);
            if (k >= 0 && v[0] >= 0 && v[0] < 26 && comps[k].racer >= 0 && comps[k].racer < HN_MAX_RACERS) {
                last_item[comps[k].racer].item = v[0];
                last_item[comps[k].racer].ms = GetTickCount64();
                if (verbose && v[0] != ITEM_TERESA) api->log("item: racer %d used %s", comps[k].racer, item_names[v[0]]);
            }
            if (k >= 0 && v[0] == ITEM_TERESA) {
                int32_t t = comps[k].boo_target;
                comps[k].boo_target = -1;
                if (verbose) api->log("item: racer %d used a Boo on racer %d", comps[k].racer, t);
                if (t >= 0 && t != comps[k].racer) {
                    lock();
                    hn_push(&hits, t, comps[k].racer, 100 + ITEM_TERESA, GetTickCount64());
                    unlock();
                }
            }
        }
    }
    if (DEV_LOG(1) && readable(msg) && !(msg & 3) && (uint32_t)rd32(msg + 4) == 0x7e13e519) {   // research: ink message
        int k = comp_slot(self);
        char line[700]; size_t len = (size_t)snprintf(line, sizeof line, "ink msg to racer %d:", k >= 0 ? comps[k].racer : -1);
        for (int o = 0; o < 0x60; o += 8) {
            uint64_t v = rd64(msg + o);
            int who = -1;
            for (int j = 0; j < 32; ++j) if (comps[j].comp && comps[j].comp == v) who = comps[j].racer;
            len += (size_t)snprintf(line + len, sizeof line - len, " %llx%s", (unsigned long long)v, who >= 0 ? "*" : "");
            if (who >= 0) len += (size_t)snprintf(line + len, sizeof line - len, "(racer %d)", who);
        }
        api->log("%s", line);
    }
    if (research && readable(msg) && !(msg & 3)) {
        uint32_t hash = (uint32_t)rd32(msg + 4);
        int32_t one[2], two[2];
        int ok1 = msg_ints(c, msg, 1, one), ok2 = msg_ints(c, msg, 2, two);
        api->log("research item msg %08x self=%llx kart=%llx one=%d:%d two=%d:%d,%d", hash, (unsigned long long)self,
                 (unsigned long long)ptr_at(self + 0x38), ok1, one[0], ok2, two[0], two[1]);
    }
    api->call_original(c);
}

#ifdef HN_EXPERIMENTAL_BLOOPER   // future update: not attributable yet (docs/estado-actual.md)
// ---- the Blooper actor (calc main+0x209f040, vtable slot main+0x35a4a50): owner kart by handle (+0x50 base, +0x58 id,
// base+0x88 id check, base+0x80 kart), owner racer [[[kart+0x248]+0xc8]+0x3c]; state +0x520 (1 flying, 2 inking);
// main+0x20a0270 marks its targets at +0x598 (one byte per racer, the owner excluded) when it starts inking.
#define GESSO_ACTORS 32
typedef struct { uint64_t actor; int32_t owner; int marked; uint8_t targets[HN_MAX_RACERS]; uint64_t seen_ms, mark_ms; int32_t state, timer; } GessoActor;
static GessoActor gesso_actors[GESSO_ACTORS];

static int32_t gesso_owner(uint64_t actor)
{
    uint64_t base = ptr_at(actor + 0x50);
    int32_t id = rd32(actor + 0x58);
    if (!base || id == -1 || rd32(base + 0x88) != id) return -1;
    uint64_t kart = ptr_at(base + 0x80);
    if (!kart || (uint32_t)(rd32(kart + 0x2c) - 7) < 5) return -1;
    uint64_t info = ptr_at(ptr_at(kart + 0x248) + 0xc8);
    if (!info) return -1;
    int32_t r = rd32(info + 0x3c);
    return r >= 0 && r < HN_MAX_RACERS ? r : -1;
}

static void gesso_calc(MkwCpu *c)
{
    uint64_t actor = c->x[0];
    api->call_original(c);
    if (!readable(actor) || (actor & 7)) return;
    int32_t owner = gesso_owner(actor);
    int marked = rd32(actor + 0x520) == 2 || rd32(actor + 0x524) == 2;
    uint64_t now = GetTickCount64();
    lock();
    GessoActor *g = NULL, *old = &gesso_actors[0];
    for (int k = 0; k < GESSO_ACTORS; ++k) {
        if (gesso_actors[k].actor == actor) g = &gesso_actors[k];
        if (gesso_actors[k].seen_ms < old->seen_ms) old = &gesso_actors[k];
    }
    if (!g) { g = old; memset(g, 0, sizeof *g); g->actor = actor; }
    if (owner >= 0) g->owner = owner;
    if (marked && !g->marked && verbose) {
        int n = 0;
        for (int r = 0; r < HN_MAX_RACERS && r < 26; ++r) n += rd8(actor + 0x598 + r) == 1;
        api->log("item: racer %d's Blooper marked %d racers", g->owner, n);
    }
    if (marked && !g->marked) g->mark_ms = now;
    g->marked = marked;
    g->state = rd32(actor + 0x520);
    g->timer = rd32(actor + 0x528);
    if (marked)
        for (int r = 0; r < HN_MAX_RACERS; ++r) g->targets[r] = r < 26 && rd8(actor + 0x598 + r) == 1;
    g->seen_ms = now;
    unlock();
}

#endif

// ---- cost of the plugin's own work (MKW_HIT_NOTIFICATIONS_LOG=1: one line a minute)
static atomic_ullong cost_ticks, cost_calls;
static double qpc_us(void)
{
    static double k;
    if (!k) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); k = 1e6 / (double)f.QuadPart; }
    return k;
}
static uint64_t cost_begin(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (uint64_t)t.QuadPart; }
static void cost_end(uint64_t t0)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    atomic_fetch_add(&cost_ticks, (uint64_t)t.QuadPart - t0);
    atomic_fetch_add(&cost_calls, 1);
    static atomic_ullong next_ms;
    uint64_t now = GetTickCount64(), n = atomic_load(&next_ms);
    if (!verbose || now < n || !atomic_compare_exchange_strong(&next_ms, &n, now + 60000)) return;
    if (!n) return;   // first call: start the clock
    uint64_t ticks = atomic_exchange(&cost_ticks, 0), calls = atomic_exchange(&cost_calls, 0);
    api->log("perf: %llu hook calls in 60 s, %.3f ms of plugin work per second (%.2f us per call)",
             (unsigned long long)calls, ticks * qpc_us() / 1000.0 / 60.0, calls ? ticks * qpc_us() / calls : 0.0);
}

// ---- hit detection: after each kart update
static void kart_work(uint64_t updater);
static void kart_update(MkwCpu *c)
{
    uint64_t updater = c->x[0];
    api->call_original(c);
    uint64_t t0 = cost_begin();
    kart_work(updater);
    cost_end(t0);
}

static void kart_work(uint64_t updater)
{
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
    // a lightning strike: reaction 6 without an attacker, within a few seconds of a lightning's use, never its user
    if (type == 6 && attacker < 0 && now - atomic_load(&thunder_ms) < 3000) {
        int32_t u = atomic_load(&thunder_user);
        if (u >= 0 && u != victim) attacker = u;
    }
    lock();
    int32_t before = -2;
    for (int i = 0; i < hits.ntracks; ++i) if (hits.tracks[i].key == reaction) before = hits.tracks[i].type;
    int added = hn_observe(&hits, reaction, victim, type, attacker, now);
    unlock();
    // a reaction that starts without a usable attacker (own item, an item without owner, the course): no notice; logged
    // so a missing notice can be traced
    if (verbose && !added && type >= 0 && before < 0 && (attacker < 0 || attacker == victim))
        api->log("hit: racer %d reaction %d without notice (attacker %d%s)", victim, type, attacker,
                 attacker == victim ? ", its own item" : "");
    if (added && verbose) {
        int li = attacker >= 0 && attacker < HN_MAX_RACERS ? last_item[attacker].item : 0;
        uint64_t age = attacker >= 0 && attacker < HN_MAX_RACERS && last_item[attacker].ms ? now - last_item[attacker].ms : 0;
        api->log("hit: racer %d hit by racer %d (reaction %d; its last item: %s, %.1f s ago)", victim, attacker, type,
                 li >= 0 && li < 26 ? item_names[li] : "?", age / 1000.0);
    }
    if (research) {   // every reaction start, with or without an attacker, and each kart's address once
        static uint64_t seen[64]; static int32_t last_type[64];
        int k;
        for (k = 0; k < 64 && seen[k] && seen[k] != reaction; ++k) {}
        if (k < 64) {
            if (!seen[k]) { seen[k] = reaction; last_type[k] = -1;
                api->log("research kart racer %d kart=%llx updater=%llx", victim, (unsigned long long)kart, (unsigned long long)updater); }
            if (type != last_type[k] && type >= 0)
                api->log("research reaction racer %d type %d sub %d attacker %d", victim, type, rd32(reaction + 0x24), attacker);
            last_type[k] = type;
        }
    }
#ifdef HN_EXPERIMENTAL_BLOOPER
    // the Blooper's ink: VehicleMoveAction ([holder+0x158]) +0x1ac rises from 0 on an inked kart. Its author is the
    // owner of the Blooper actor that marked this racer (gesso_calc), never a guess from timing.
    uint64_t action = ptr_at(holder + VM_ACTION);
    if (action && victim >= 0 && victim < HN_MAX_RACERS) {
        static int32_t ink_prev[HN_MAX_RACERS];
        static uint64_t ink_clear_ms[HN_MAX_RACERS];   // when this kart's ink last went back to 0
        int32_t ink = rd32(action + ACTION_INK);
        if (ink <= 0 && ink_prev[victim] > 0) ink_clear_ms[victim] = now;
        if (ink > 0 && ink_prev[victim] <= 0) {
            int32_t user = -1, owners = 0;
            lock();
            for (int k = 0; k < GESSO_ACTORS; ++k) {
                const GessoActor *g = &gesso_actors[k];
                if (!g->actor || now - g->seen_ms > 1000 || !g->marked || g->owner < 0 || g->owner == victim) continue;
                if (!g->targets[victim]) continue;
                // a Blooper that marked this kart during an earlier ink (or before it) already had its effect: only
                // the ones that marked it while it was clean can have started this ink
                if (g->mark_ms <= ink_clear_ms[victim]) continue;
                if (g->owner != user) { user = g->owner; ++owners; }
                if (DEV_LOG(1))
                    api->log("ink candidate: actor %llx owner %d state %d timer %d seen %llu ms ago, marked %llu ms ago",
                             (unsigned long long)g->actor, g->owner, g->state, g->timer,
                             (unsigned long long)(now - g->seen_ms), (unsigned long long)(now - g->mark_ms));
            }
            if (owners != 1) user = -1;   // no Blooper marked this racer, or two did: nobody is named
            if (user >= 0) hn_push(&hits, victim, user, HN_TYPE_VICTIM_ONLY + ITEM_GESSO, now);
            unlock();
            if (verbose) api->log("item: racer %d inked (level %d) by racer %d (%d Blooper owners marked it)", victim, ink,
                                  user, owners);
        }
        ink_prev[victim] = ink;
    }
#endif
    if (demo && victim == demo_me) demo_tick(now);
}

static void battle_rule_update(MkwCpu *c)
{
    atomic_store(&battle_seen_ms, GetTickCount64());
    api->call_original(c);
}

// ---- nn::ui2d::Pane (MKW 1.8.0): +0x08 sibling link, +0x18 parent, +0x20 children list head, +0x30 translate,
// +0x3c rotate, +0x48 scale, +0x50 size, +0x58 flags (bit 0 visible), +0x59 alpha, +0xb0 name[24]
enum { PANE_LINK = 0x08, PANE_PARENT = 0x18, PANE_KIDS = 0x20, PANE_T = 0x30, PANE_R = 0x3c, PANE_S = 0x48,
       PANE_SIZE = 0x50, PANE_FLAG = 0x58, PANE_ALPHA = 0x59, PANE_NAME = 0xb0, CTRL_ROOT_WRAPPER = 0x1b8,
       WRAPPER_PANE = 8 };

static int is_pane(uint64_t p)
{
    if (!readable(p) || (p & 7)) return 0;
    uint64_t vt = rd64(p);
    return vt >= main_base + 0x3600000 && vt < main_base + 0x3800000;
}

static int pane_is(uint64_t p, const char *name)
{
    return strncmp((const char *)mkw_guest_ptr(p + PANE_NAME), name, 24) == 0;
}

static uint64_t pane_find(uint64_t p, const char *name, int depth)
{
    if (!is_pane(p) || depth > 12) return 0;
    if (pane_is(p, name)) return p;
    uint64_t head = p + PANE_KIDS, node = rd64(head);
    for (int n = 0; node != head && n < 64; ++n) {
        if (!readable(node)) return 0;
        uint64_t got = pane_find(node - PANE_LINK, name, depth + 1);
        if (got) return got;
        node = rd64(node);
    }
    return 0;
}

// Flags +0x58 bit 4: the pane's matrix must be computed again (what the game's own setters raise)
static void pane_dirty(uint64_t p) { wr8(p + PANE_FLAG, (uint8_t)(rd8(p + PANE_FLAG) | 0x10)); }
static void pane_xy(uint64_t p, float x, float y)
{
    if (!p) return;
    memcpy(mkw_guest_ptr(p + PANE_T), &x, 4);
    memcpy(mkw_guest_ptr(p + PANE_T + 4), &y, 4);
    pane_dirty(p);
}
static void pane_scale(uint64_t p, float x, float y)
{
    if (!p) return;
    memcpy(mkw_guest_ptr(p + PANE_S), &x, 4);
    memcpy(mkw_guest_ptr(p + PANE_S + 4), &y, 4);
    pane_dirty(p);
}
static float pane_f(uint64_t p, int off) { float v; memcpy(&v, mkw_guest_ptr(p + off), 4); return v; }
static void pane_show(uint64_t p, int on)
{
    if (!p) return;
    uint8_t f = rd8(p + PANE_FLAG);
    wr8(p + PANE_FLAG, on ? (uint8_t)(f | 1) : (uint8_t)(f & ~1));
}

enum {   // groups of the staged entrance and exit
    LEAF_A_ICON, LEAF_A_ICON2, LEAF_A_NAME, LEAF_A_BURST,     // attacker (Damaged part)
    LEAF_V_ICON, LEAF_V_ICON2, LEAF_V_NAME, LEAF_V_BURST,     // victim (Hit part)
    LEAF_ARROW, LEAF_H_TOMA, LEAF_H_AY, LEAF_N
};

// ---- one local player's HUD panel: its "¡AY!" (Damaged) and "¡TOMA!" (Hit) notices
enum { MODE_NONE, MODE_TOMA, MODE_AY };
typedef struct {
    int player;
    uint64_t ctrl[2];          // [0] Damaged ("¡AY!"), [1] Hit ("¡TOMA!")
    HnCursor cursor[2];
    int ready;                 // 1 panes found, -1 not usable (phase A style only)
    uint64_t part[2], root;
    uint64_t hit_msg, hit_base;                       // Hit: T_Msg_00, P_Base_00
    uint64_t dmg_msg, dmg_pict, dmg_name, dmg_all;    // Damaged: N_LR_00, N_Pict_00, A_FlagIconName_00, N_All_00
    uint64_t vc, vc_id, vc_hide[6];                   // Hit's video chat marker (drawn, unused in a race)
    uint64_t arrow, arrow_text, arrow_win;            // its name label (N_CrownState_00, T_Name_00, W_window_00)
    int arrow_set;                                    // the label holds the arrow glyph
    // impact pops: the portrait leaves (P_CharaIcon_00/01) of [0] attacker, [1] victim, their layout translate and
    // scale, and whether a pop left them changed
    uint64_t pop_pane[2][2];
    float pop_base[2][2][3];
    int popped[2];
    double pop_ref;            // the pair (t0) the pops below belong to
    float pop_start[2];        // when each pop started (seconds from the pair's start), < 0 not yet
    float pop_last[2];         // attacker portrait's last global scale and height, to see it settle
    int pop_settle;            // frames it has stayed put
    // leaves faded by the plugin (index: LEAF_*), their layout alpha, the alpha shown now
    uint64_t leaf[LEAF_N];
    uint8_t leaf_base[LEAF_N];
    float leaf_now[LEAF_N];
    uint64_t hit_icon, dmg_icon, hit_tname, dmg_tname, dmg_tmsg;
    uint64_t dmg_inout, hit_inout;   // N_InOut_03 (Damaged body), N_InOut_01 (Hit body): driven by the plugin while shown
    float hit_font, dmg_font, hit_icon_w, dmg_icon_w;
    double t0;                 // pair start (seconds, QPC), < 0 none
    int arming;                // a pair waits for both halves to open before its staged entrance starts
    double arm_t;              // when it began waiting (it waits at most 0.25 s)
    double fade_last;          // last fade step of this panel (each panel keeps its own clock)
    float rest[6];             // victim portrait (x, y, scale) and name (x, y, scale) once its notice settled
    int rest_ok;
    float root_w, root_h;
    int mode;
    int32_t shown[2];          // racer shown by each control's last pending notice
    int secondary;             // control that still has to show the panel's own racer, -1 none
    int32_t secondary_racer;
    struct { int set, logged; int32_t racer; double t0; uint64_t tex, seed; char name[64]; } want[2];   // portrait per control
    uint64_t icon_seed;        // a racer icon texture seen bound in this HUD: its icon textures are allocated around it
} Panel;
static Panel panels[8];
static int npanels;
static int hybrid = 1;         // 0: phase A style only (MKW_HIT_NOTIFICATIONS_STYLE=native)

// cx, cy: centre of the pair in HUD units (origin at the centre, y up); d: half the distance between portraits;
// scale: of the whole pair; dmg_scale, dmg_dy: the Damaged part against the Hit part; name_y: Damaged name under its
// portrait; head_y: header height; arrow_s, arrow_dy: chevron size and height.
typedef struct { float cx, cy, d, scale, dmg_scale, dmg_dy, name_y, head_y, arrow_s, arrow_dy, name_s; } Place;
static Place tune_place;
static int tune_on;

static int32_t panel_player(MkwCpu *c, uint64_t ctrl)
{
    uint64_t saved[8];
    memcpy(saved, c->x, sizeof saved);
    uint64_t player = api->call(c, rd64(rd64(ctrl) + CTRL_PANEL_PLAYER_SLOT), 1, ctrl) & 0xffffffffu;
    memcpy(c->x, saved, sizeof saved);
    return (int32_t)player;
}

static int32_t player_racer(MkwCpu *c, int32_t player)
{
    uint64_t saved[8];
    memcpy(saved, c->x, sizeof saved);
    uint64_t racer = api->call(c, FN(panel_racer), 3, (uint64_t)0, (uint64_t)(uint32_t)player, (uint64_t)0);
    memcpy(c->x, saved, sizeof saved);
    if (!readable(racer) || (racer & 3)) return -1;
    return rd32(racer);
}

static Panel *panel_for(MkwCpu *c, uint64_t ctrl, int toma)
{
    for (int i = 0; i < npanels; ++i)
        if (panels[i].ctrl[toma] == ctrl) return &panels[i];
    int32_t player = panel_player(c, ctrl);
    lock();
    Panel *p = NULL;
    for (int i = 0; i < npanels; ++i)
        if (panels[i].player == player) p = &panels[i];
    if (!p) {
        if (npanels == 8) npanels = 0;
        p = &panels[npanels++];
        memset(p, 0, sizeof *p);
        p->player = player;
        p->secondary = -1;
    }
    p->ctrl[toma] = ctrl;   // a new HUD: find its panes again
    hn_cursor_reset(&p->cursor[toma], &hits);
    p->ready = 0;
    unlock();
    return p;
}



static void panel_init(Panel *p)
{
    p->ready = -1;
    // nothing of an earlier HUD is kept: no pane, no pair on screen, no arrow text
    memset(p->part, 0, sizeof p->part);
    p->arrow = 0; p->arrow_set = 0;
    p->t0 = -1; p->arming = 0; p->rest_ok = 0;
    p->mode = MODE_NONE; p->secondary = -1; p->shown[0] = p->shown[1] = -1;
    if (!hybrid) return;
    uint64_t dmg = ptr_at(ptr_at(p->ctrl[0] + CTRL_ROOT_WRAPPER) + WRAPPER_PANE);
    uint64_t hit = ptr_at(ptr_at(p->ctrl[1] + CTRL_ROOT_WRAPPER) + WRAPPER_PANE);
    if (!is_pane(dmg) || !pane_is(dmg, "L_Damage_00") || !is_pane(hit) || !pane_is(hit, "L_Hit_00")) {
        api->log("hit-notifications: notice panes not found, native style kept");
        return;
    }
    uint64_t root = hit;
    for (int n = 0; n < 16 && is_pane(rd64(root + PANE_PARENT)); ++n) root = rd64(root + PANE_PARENT);
    p->part[0] = dmg;
    p->part[1] = hit;
    p->root = root;
    p->hit_msg = pane_find(hit, "T_Msg_00", 0);
    p->hit_base = pane_find(hit, "P_Base_00", 0);
    p->dmg_msg = pane_find(dmg, "N_LR_00", 0);
    p->dmg_pict = pane_find(dmg, "N_Pict_00", 0);
    p->dmg_name = pane_find(dmg, "A_FlagIconName_00", 0);
    p->dmg_all = pane_find(dmg, "N_All_00", 0);
    if (p->dmg_all && rd64(p->dmg_all + PANE_PARENT) != dmg) p->dmg_all = 0;
    if (!p->hit_msg || !p->hit_base || !p->dmg_msg || !p->dmg_pict || !p->dmg_name || !p->dmg_all) {
        api->log("hit-notifications: notice layout differs, native style kept");
        return;
    }
    p->vc = pane_find(hit, "L_VideoChat_00", 0);
    p->vc_id = pane_find(p->vc, "N_ID_00", 0);
    p->arrow = pane_find(p->vc_id, "N_CrownState_00", 0);
    p->arrow_text = pane_find(p->arrow, "T_Name_00", 0);
    p->arrow_win = pane_find(p->arrow, "W_window_00", 0);
    static const char *const others[6] = {"N_Frame_00", "N_Crown_00", "N_Star_00", "N_Arrow_00", "N_Arrow_01", "N_VRS_00"};
    for (int k = 0; k < 6; ++k) p->vc_hide[k] = pane_find(p->vc, others[k], 0);
    // the game's own text box: a text buffer at +0x200 of capacity +0x1f8 (UTF-16), filled by FN_SET_TEXT
    if (!p->vc || !p->vc_id || !p->arrow || !p->arrow_text || rd32(p->arrow_text + 0x1f8) < 2
        || !readable(rd64(p->arrow_text + 0x200))) {
        p->arrow = 0;
        api->log("hit-notifications: arrow label not found, pair shown without arrow");
    }
    p->hit_icon = pane_find(hit, "N_CharaIcon_00", 0);
    p->dmg_icon = pane_find(dmg, "N_CharaIcon_00", 0);
    uint64_t hi = pane_find(p->hit_icon, "P_CharaIcon_00", 0), di = pane_find(p->dmg_icon, "P_CharaIcon_00", 0);
    // the names the controls fill (their own +0x1c0 pane wrappers, not the video chat marker's)
    p->hit_tname = ptr_at(ptr_at(p->ctrl[1] + 0x1c0) + WRAPPER_PANE);
    p->dmg_tname = ptr_at(ptr_at(p->ctrl[0] + 0x1c0) + WRAPPER_PANE);
    if (!is_pane(p->hit_tname) || !pane_is(p->hit_tname, "T_Name_00")) p->hit_tname = 0;
    if (!is_pane(p->dmg_tname) || !pane_is(p->dmg_tname, "T_Name_00")) p->dmg_tname = 0;
    p->dmg_tmsg = pane_find(p->dmg_msg, "T_Msg_00", 0);
    if (!p->hit_icon || !p->dmg_icon || !hi || !di || !p->hit_tname || !p->dmg_tname || !p->dmg_tmsg) {
        api->log("hit-notifications: portrait panes differ, native style kept");
        return;
    }
    p->hit_icon_w = pane_f(hi, PANE_SIZE);
    p->dmg_icon_w = pane_f(di, PANE_SIZE);
    p->hit_font = pane_f(p->hit_tname, 0xfc);   // nn::ui2d::TextBox font size (w, h) at +0xf8
    p->dmg_font = pane_f(p->dmg_tname, 0xfc);
    if (!(p->hit_font > 1 && p->dmg_font > 1 && p->hit_icon_w > 1 && p->dmg_icon_w > 1)) {
        api->log("hit-notifications: portrait sizes unreadable, native style kept");
        return;
    }
    const uint64_t leaves[LEAF_N] = {
        di, pane_find(p->dmg_icon, "P_CharaIcon_01", 0), p->dmg_tname, pane_find(p->dmg_pict, "P_pict_00", 0),
        hi, pane_find(p->hit_icon, "P_CharaIcon_01", 0), p->hit_tname, p->hit_base,
        p->arrow_text, p->hit_msg, p->dmg_tmsg};
    for (int k = 0; k < LEAF_N; ++k) {
        p->leaf[k] = leaves[k];
        p->leaf_base[k] = leaves[k] ? rd8(leaves[k] + PANE_ALPHA) : 0;
        if (k == LEAF_A_ICON || k == LEAF_V_ICON || k == LEAF_A_NAME || k == LEAF_V_NAME || k == LEAF_ARROW ||
            k >= LEAF_H_TOMA)
            p->leaf_base[k] = 255;
        p->leaf_now[k] = 0;
    }
    p->dmg_inout = pane_find(dmg, "N_InOut_03", 0);
    p->hit_inout = rd64(p->hit_icon + PANE_PARENT);
    if (!is_pane(p->hit_inout) || !pane_is(p->hit_inout, "N_InOut_01")) p->hit_inout = 0;
    p->t0 = -1;
    p->rest_ok = 0;
    p->root_w = pane_f(root, PANE_SIZE);
    p->root_h = pane_f(root, PANE_SIZE + 4);
    for (int s = 0; s < 2; ++s) {
        p->popped[s] = 0;
        for (int k = 0; k < 2; ++k) {
            uint64_t q = p->leaf[(s ? LEAF_V_ICON : LEAF_A_ICON) + k];
            float sc = q ? pane_f(q, PANE_S) : 0;
            p->pop_pane[s][k] = sc > 0.05f && sc < 8 ? q : 0;
            if (p->pop_pane[s][k]) {
                p->pop_base[s][k][0] = pane_f(q, PANE_T);
                p->pop_base[s][k][1] = pane_f(q, PANE_T + 4);
                p->pop_base[s][k][2] = sc;
            }
        }
    }
    memset(p->want, 0, sizeof p->want);
    p->icon_seed = 0;   // a new HUD: the icon textures of the previous one may be gone
    p->ready = 1;
    api->log("hit-notifications: panel %d hybrid ready (HUD %.0fx%.0f)", p->player, p->root_w, p->root_h);
    if (DEV_LOG(1)) {
        uint64_t w = ptr_at(p->ctrl[1] + 0x1c0), tbl = ptr_at(w + 0x10), fn = ptr_at(tbl + 0x478);
        api->log("settext: wrapper=%llx table=main+%llx fn=main+%llx", (unsigned long long)w,
                 (unsigned long long)(tbl - main_base), (unsigned long long)(fn - main_base));
    }
    if (DEV_LOG(1))
        api->log("panes: hit=%llx hit_msg=%llx dmg=%llx dmg_msg_text=%llx", (unsigned long long)hit,
                 (unsigned long long)p->hit_msg, (unsigned long long)dmg, (unsigned long long)pane_find(dmg, "T_Msg_00", 0));
}

// Where the pair goes: left side of the panel, below the item slots, clear of the kart, the road centre, the minimap
// (right), the position (bottom right) and coins and laps (bottom left).
static Place place_for(const Panel *p)
{
    if (tune_on) return tune_place;
    Place pl;
    float w = p->root_w > 0 ? p->root_w : 1920, h = p->root_h > 0 ? p->root_h : 1080;
    pl.scale = h >= 1000 ? 1.0f : 0.75f;
    pl.d = 120 * pl.scale;
    pl.cx = -w / 2 + (w >= 1900 ? 300 : 210) * pl.scale + pl.d;
    pl.cy = h / 2 * 0.30f;
    pl.dmg_scale = 0.93f;
    pl.dmg_dy = -100;
    pl.name_y = 8;
    pl.head_y = 100;
    pl.arrow_s = 2.9f;   // global scale of the arrow glyph against the victim portrait
    pl.arrow_dy = 0;
    pl.name_s = 0.95f;
    return pl;
}

// development only: mods/hit-notifications/tune.txt with the eleven numbers of Place, read again every two seconds in
// demo mode
static void tune_reload(void)
{
    static uint64_t next;
    uint64_t now = GetTickCount64();
    if (!demo || now < next) return;
    next = now + 2000;
    char path[600];
    snprintf(path, sizeof path, "%s/tune.txt", api->mod_dir);
    FILE *f = fopen(path, "r");
    if (!f) { tune_on = 0; return; }
    Place t;
    tune_on = fscanf(f, "%f %f %f %f %f %f %f %f %f %f %f", &t.cx, &t.cy, &t.d, &t.scale, &t.dmg_scale, &t.dmg_dy,
                     &t.name_y, &t.head_y, &t.arrow_s, &t.arrow_dy, &t.name_s) == 11;
    if (tune_on) tune_place = t;
    fclose(f);
}

static void pane_alpha(uint64_t p, uint8_t a) { if (p) wr8(p + PANE_ALPHA, a); }

// nn::ui2d::Pane global matrix (3x4, row major) at +0x70: scale m00 +0x70, x +0x7c, y +0x8c. Written by the game when
// it lays the panes out, after the plugin's calc hook: what the plugin reads is the previous frame.
static float gsc(uint64_t p) { return pane_f(p, 0x70); }
static float gx(uint64_t p) { return pane_f(p, 0x7c); }
static float gy(uint64_t p) { return pane_f(p, 0x8c); }

// A pane's global placement (no rotation in these layouts). Container panes keep their own matrix; for a leaf it is
// derived from its parent's matrix and its own local values, which stays right while the leaf is faded out.
// The HUDs of the right-hand panels in 3 and 4 player split screen are mirrored (a negative x scale above them): s is
// the scale's size and fx its x sign.
typedef struct { float x, y, s, fx; } Glb;
static int glb_ok(const Glb *g)
{
    return g->s > 0.01f && g->s < 20 && g->x > -1e4f && g->x < 1e4f && g->y > -1e4f && g->y < 1e4f;
}
static int glb_mtx(uint64_t p, Glb *g)
{
    if (!p) return 0;
    float m = gsc(p);
    g->s = m < 0 ? -m : m; g->fx = m < 0 ? -1.0f : 1.0f; g->x = gx(p); g->y = gy(p);
    return glb_ok(g);
}
static int glb_parent(uint64_t p, Glb *g) { return p && glb_mtx(rd64(p + PANE_PARENT), g); }
static int glb_leaf(uint64_t p, Glb *g)
{
    Glb q;
    if (!glb_parent(p, &q)) return 0;
    float ls = pane_f(p, PANE_S);
    g->s = q.s * (ls < 0 ? -ls : ls);
    g->fx = ls < 0 ? -q.fx : q.fx;
    g->x = q.x + q.fx * q.s * pane_f(p, PANE_T);
    g->y = q.y + q.s * pane_f(p, PANE_T + 4);
    return glb_ok(g);
}

// Places pane p (scale and position) so that `ref` (p, or a pane inside p whose placement relative to p is read from
// the last frame's matrices) is drawn at (tx, ty) with global scale ts, never mirrored. Not cumulative: every frame is
// solved from the parent's matrix, so a stale matrix cannot make it drift. ts <= 0 keeps the scale.
static void place(uint64_t p, uint64_t ref, int ref_is_leaf, float tx, float ty, float ts)
{
    Glb par, pg, rg;
    if (!glb_parent(p, &par) || !glb_mtx(p, &pg)) return;
    if (!(ref == p ? (rg = pg, 1) : ref_is_leaf ? glb_leaf(ref, &rg) : glb_mtx(ref, &rg))) return;
    float own = pane_f(p, PANE_S);
    float k = rg.s / pg.s;                      // ref's scale inside p
    float ns = ts > 0 ? ts / (par.s * k) : (own < 0 ? -own : own);  // p's new local scale
    if (!(ns > 0.05f && ns < 8)) return;
    // ref's offset from p, in p's local units, then p's new local position; p's x scale takes the parent's sign, so
    // p is drawn unmirrored
    float ox = (rg.x - pg.x) / (pg.fx * pg.s), oy = (rg.y - pg.y) / pg.s;
    float lx = (tx - par.s * ns * ox - par.x) / (par.fx * par.s), ly = (ty - par.y) / par.s - oy * ns;
    pane_scale(p, ns * par.fx, ns);
    pane_xy(p, lx, ly);
}

static double now_s(void)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}

// Staged entrance and exit (seconds from the pair's start): attacker, arrow, victim, header; the header leaves first,
// then the pair together.
enum { G_ATTACKER, G_ARROW, G_VICTIM, G_HEADER };
static const float stage_in[4] = {0.00f, 0.08f, 0.16f, 0.24f};
#define T_FADE 0.12f
#define T_HEADER_OUT 1.84f
#define T_PAIR_OUT 2.00f
#define T_CLOSE 2.24f
static float envelope(int g, double t)
{
    if (t < 0) return 0;
    float a = (float)((t - stage_in[g]) / T_FADE);
    float out = g == G_HEADER ? T_HEADER_OUT : T_PAIR_OUT;
    float b = (float)((out + 0.2 - t) / 0.2);
    if (a > b) a = b;
    return a < 0 ? 0 : a > 1 ? 1 : a;
}

static void panel_fade(Panel *p, double t, int toma)
{
    double now = now_s();
    float dt = (float)(now - p->fade_last);
    p->fade_last = now;
    if (dt > 0.1f || dt < 0) dt = 0.1f;
    for (int k = 0; k < LEAF_N; ++k) {
        if (!p->leaf[k]) continue;
        int g = k <= LEAF_A_BURST ? G_ATTACKER : k <= LEAF_V_BURST ? G_VICTIM : k == LEAF_ARROW ? G_ARROW : G_HEADER;
        float target = envelope(g, t);
        if ((k == LEAF_H_TOMA && !toma) || (k == LEAF_H_AY && toma)) target = 0;
        // rate limit: a new notice over an open one never jumps
        float step = dt / T_FADE, d = target - p->leaf_now[k];
        if (d > step) d = step;
        if (d < -step) d = -step;
        p->leaf_now[k] += d;
        pane_alpha(p->leaf[k], (uint8_t)(p->leaf_base[k] * p->leaf_now[k] + 0.5f));
    }
}

static void panel_layout(Panel *p)
{
    tune_reload();
    Place pl = place_for(p);
    float s = pl.scale;
    int toma = p->mode != MODE_AY;
    // Closed is state 1 of both controls' state machines (+0x230 Hit, +0x238 Damaged)
    if (p->arming && ((rd32(p->ctrl[1] + 0x230) != 1 && rd32(p->ctrl[0] + 0x238) != 1) || now_s() - p->arm_t > 0.25)) {
        p->arming = 0;
        p->t0 = now_s();
    }
    double t = p->t0 >= 0 ? now_s() - p->t0 : -1;

    // the victim (Hit part) is placed directly; everything else follows its portrait as the game draws it
    // in a mirrored HUD the pair goes to the mirrored place (under the item slots, on the right) and is unmirrored
    Glb hp;
    float fx = glb_parent(p->part[1], &hp) ? hp.fx : 1.0f;
    pane_xy(p->part[1], pl.cx + fx * pl.d, pl.cy);
    pane_scale(p->part[1], s * fx, s);
    pane_show(p->part[1], 1);
    Glb hi, hn;
    int live = glb_mtx(p->hit_icon, &hi) && hi.s > 0.2f && glb_leaf(p->hit_tname, &hn);
    // the victim's settled placement (Opened for a while) is the reference: the attacker does not copy its In pop
    if (live && rd32(p->ctrl[1] + 0x230) == 0 && rd32(p->ctrl[1] + 0x234) > 12) {
        const float r[6] = {hi.x, hi.y, hi.s, hn.x, hn.y, hn.s};
        memcpy(p->rest, r, sizeof r);
        p->rest_ok = 1;
    }
    if (p->rest_ok) {
        hi.x = p->rest[0]; hi.y = p->rest[1]; hi.s = p->rest[2];
        hn.x = p->rest[3]; hn.y = p->rest[4]; hn.s = p->rest[5];
        live = 1;
    }
    if (live) {
        float lx = hi.x - 2 * pl.d;
        // the attacker portrait: same drawn size (the two parts use 75 and 80 unit icons), same height, 2d to the left
        {
            Glb par, ag, ig;
            if (glb_parent(p->dmg_all, &par) && glb_mtx(p->dmg_all, &ag) && glb_mtx(p->dmg_icon, &ig)) {
                float ns = hi.s * p->hit_icon_w / p->dmg_icon_w / (par.s * (ig.s / ag.s));
                if (ns > 0.05f && ns < 8) pane_scale(p->dmg_all, ns, ns);
            }
        }
        place(p->part[0], p->dmg_icon, 0, lx, hi.y, -1);
        // names: same type size and height, centred under their portraits; two long names shrink together just
        // enough not to meet (text length +0x208 in UTF-16 units, glyph width +0xf8, about 0.6 of it per glyph)
        float wl = (float)rd32(p->dmg_tname + 0x208) * pane_f(p->dmg_tname, 0xf8) / p->dmg_font;
        float wr = (float)rd32(p->hit_tname + 0x208) * pane_f(p->hit_tname, 0xf8) / p->hit_font;
        float need = 0.6f * p->hit_font * hn.s * (wl + wr) * 0.5f, room = 2 * pl.d - 22 * s;
        float fit = need > room && need > 0 ? room / need : 1;
        if (fit < 0.6f) fit = 0.6f;
        place(p->dmg_name, p->dmg_tname, 1, lx, hn.y, hn.s * fit * p->hit_font / p->dmg_font);
        place(p->hit_tname, p->hit_tname, 1, hi.x, hn.y, hn.s * fit);
        // one header, centred over the pair, above the portraits
        float hy = hi.y + 0.5f * p->hit_icon_w * hi.s + 44 * s;
        place(p->hit_msg, p->hit_msg, 1, hi.x - pl.d, hy, -1);
        Glb hm;
        float head_s = glb_leaf(p->hit_msg, &hm) ? hm.s : hi.s;
        place(p->dmg_msg, p->dmg_tmsg, 1, hi.x - pl.d, hy, head_s);
        // the arrow, halfway, at portrait height
        // the arrow, at portrait height, in the free gap: the burst sits on the right in a ¡TOMA!, on the left in an ¡AY!
        float ax = hi.x - pl.d + (toma ? -24 : 14) * s;
        if (p->arrow && p->arrow_set) place(p->arrow, p->arrow_text, 1, ax, hi.y + pl.arrow_dy * s, hi.s * pl.arrow_s);
    }
    // the native bursts mark the other racer; smaller than in a battle so they leave room for the arrow
    pane_show(p->hit_msg, toma);
    pane_show(p->hit_base, toma);
    pane_scale(p->hit_base, 0.62f, 0.62f);
    pane_show(p->dmg_msg, !toma);
    pane_show(p->dmg_pict, !toma);
    if (p->arrow && p->arrow_set) {
        pane_show(p->vc, 1);
        pane_alpha(p->vc_id, 255);
        pane_show(p->vc_id, 1);
        for (int k = 0; k < 6; ++k) pane_show(p->vc_hide[k], 0);
        pane_show(p->arrow_win, 0);
        for (uint64_t q = p->arrow_text; q && q != p->vc; q = rd64(q + PANE_PARENT)) {   // N_Name_00 starts hidden
            pane_show(q, 1);
            if (q != p->arrow_text && rd8(q + PANE_ALPHA) == 0) pane_alpha(q, 255);
        }
    }
    panel_fade(p, t, toma);
    if (DEV_LOG(1)) {
        static int n;
        if (++n % 30 == 0)
        {
            Glb a = {0}, b = {0}, c = {0}, d = {0}, e = {0}, f = {0};
            glb_mtx(p->hit_icon, &a); glb_mtx(p->dmg_icon, &b); glb_leaf(p->hit_tname, &c); glb_leaf(p->dmg_tname, &d);
            if (p->arrow) glb_leaf(p->arrow_text, &e);
            glb_leaf(toma ? p->hit_msg : p->dmg_tmsg, &f);
            Glb pp = {0}, pg = {0}, ag = {0};
            glb_parent(p->part[0], &pp); glb_mtx(p->part[0], &pg); glb_mtx(p->dmg_all, &ag);
            api->log("geom part0 local (%.1f,%.1f) s %.2f glb (%.1f,%.1f) %.2f parent (%.1f,%.1f) %.2f all (%.1f,%.1f) %.2f "
                     "all local (%.1f,%.1f) %.2f", pane_f(p->part[0], PANE_T), pane_f(p->part[0], PANE_T + 4),
                     pane_f(p->part[0], PANE_S), pg.x, pg.y, pg.s, pp.x, pp.y, pp.s, ag.x, ag.y, ag.s,
                     pane_f(p->dmg_all, PANE_T), pane_f(p->dmg_all, PANE_T + 4), pane_f(p->dmg_all, PANE_S));
            api->log("geom t=%.2f icons %.2f (%.0f,%.0f) / %.2f (%.0f,%.0f) names %.1f/%.1f px at (%.0f,%.0f)/(%.0f,%.0f) "
                     "arrow %.2f (%.0f,%.0f) head %.2f (%.0f,%.0f)", t, a.s * p->hit_icon_w, a.x, a.y,
                     b.s * p->dmg_icon_w, b.x, b.y, c.s * p->hit_font, d.s * p->dmg_font, c.x, c.y, d.x, d.y, e.s, e.x,
                     e.y, f.s, f.x, f.y);
            for (uint64_t q = p->arrow_text; q && is_pane(q); q = rd64(q + PANE_PARENT)) {
                api->log("arrow chain panel %d %.24s flags %02x alpha %u glb %.2f (%.0f,%.0f) local (%.1f,%.1f) %.2f",
                         p->player, (const char *)mkw_guest_ptr(q + 0xb0), rd8(q + PANE_FLAG), rd8(q + PANE_ALPHA), gsc(q),
                         gx(q), gy(q), pane_f(q, PANE_T), pane_f(q, PANE_T + 4), pane_f(q, PANE_S));
                if (q == p->root) break;
            }
            if (p->arrow_text)
                api->log("arrow text panel %d len %u ch %04x", p->player, rd32(p->arrow_text + 0x208),
                         readable(rd64(p->arrow_text + 0x200)) ? *(const uint16_t *)mkw_guest_ptr(rd64(p->arrow_text + 0x200)) : 0);
        }
    }
}

// The pending notice the game itself would set: Hit shows +0x278 and checks +0x280 against the panel's racer,
// Damaged shows +0x280 and checks +0x288.
static void set_pending(MkwCpu *c, uint64_t ctrl, int toma, int32_t shown, int32_t checked)
{
    // An open control keeps its racer (the Damaged one ignores a new one until it closes): it goes back to Closed
    // first, through the game's own state change, so both halves open together with the new racers. Closed waits
    // 30 frames before it opens again: skipped.
    uint64_t sm = ctrl + (toma ? 0x228 : 0x230);
    if (rd32(sm + 8) != 1) {
        uint64_t saved[8];
        memcpy(saved, c->x, sizeof saved);
        api->call(c, FN(state_change), 2, sm, (uint64_t)1);
        memcpy(c->x, saved, sizeof saved);
    }
    if (rd32(sm + 8) == 1 && rd32(sm + 12) < 30) wr32(sm + 12, 30);
    if (toma) {
        wr32(ctrl + HIT_VICTIM, shown);
        wr32(ctrl + HIT_ATTACKER, checked);
        atomic_thread_fence(memory_order_release);
        wr8(ctrl + HIT_PENDING, 1);
    } else {
        wr32(ctrl + DMG_ATTACKER, shown);
        wr32(ctrl + DMG_VICTIM, checked);
        // The Damaged In state of 1.9.0 (main+0x24b6278) reads its "racer shown" flag (+0x2c4) before setting it and,
        // the first time, shows racer 0 instead of the attacker: the first notice of every HUD drew racer 0's
        // portrait and name (player 1's in split screen). With the flag already set it always shows +0x280. In 1.8.0
        // the same flag is set there unconditionally, so this changes nothing.
#ifdef HN_DEV
        if (!no_shown_fix)
#endif
        wr8(ctrl + DMG_SHOWN_SET, 1);
        atomic_thread_fence(memory_order_release);
        wr8(ctrl + DMG_PENDING, 1);
    }
}

// Teams (what the game's battle notices check, main+0x23b692c): a control's racer list (0x8974a0, 0xc75dc0), entries
// of 0xd8 bytes; 0x8f8b10 gives an entry's team, 0 outside team play.
static uint64_t racer_list(MkwCpu *c, uint64_t ctrl)
{
    uint64_t saved[8], sp;
    memcpy(saved, c->x, sizeof saved);
    int32_t handle = (int32_t)api->call(c, FN(racer_list_handle), 1, ctrl);
    uint64_t g = scratch_take(c, 4, &sp);
    wr32(g, handle);
    uint64_t list = api->call(c, FN(racer_list), 1, g);
    c->sp = sp;
    memcpy(c->x, saved, sizeof saved);
    return readable(list) && !(list & 7) ? list : 0;
}

static int32_t racer_team(MkwCpu *c, uint64_t ctrl, int32_t racer)
{
    if (racer < 0) return -1;
    uint64_t list = racer_list(c, ctrl);
    uint64_t saved[8];
    memcpy(saved, c->x, sizeof saved);
    int32_t team = -1;
    if (list && racer < rd32(list + 8)) {
        uint64_t entry = rd64(list + 0x10) + (uint64_t)racer * 0xd8;
        if (readable(entry)) team = (int32_t)api->call(c, FN(racer_team), 1, entry);
    }
    memcpy(c->x, saved, sizeof saved);
    return team;
}

// ---- portraits of the current appearance
// A notice portrait (P_CharaIcon_00) shows the texture its material holds at +0x78, a racer icon texture named
// "CommonCharaIcon_Driver_<variant>_00". The game binds it when the notice opens, finding the texture of the racer's
// appearance among those registered when the race started. An appearance that changes during the race (an outfit
// from food) gets its texture loaded under its own name, but the notice does not find it and leaves the texture of the
// control's previous notice: another racer's portrait under the right name. So the plugin names the texture itself.
// The appearance is the racer entry's +0x58 hash; the game's design table (the tree read by main+0x4e20e0) maps it to
// a design set whose +0x148 is "Driver_<variant>_00". Only a loaded texture with exactly that name is bound, never
// another one; if there is none the game's own binding stays.
static int mapped(uint64_t a, size_t n);

static uint64_t design_set(uint32_t hash)
{
    uint64_t g = ptr_at(main_base + prof->design_db), p = g && mapped(g, 8) ? ptr_at(g) : 0;
    uint64_t q = p && mapped(p + 0x20, 8) ? ptr_at(p + 0x20) : 0, r = q && mapped(q + 8, 8) ? ptr_at(q + 8) : 0;
    uint64_t n = r && mapped(r + 0x28, 8) ? ptr_at(r + 0x28) : 0;
    for (int i = 0; n && i < 64 && mapped(n, 0x28); ++i) {   // a balanced tree: a few dozen levels at most
        uint32_t k = (uint32_t)rd32(n + 0x18);
        if (hash == k) return ptr_at(n + 0x20);
        n = ptr_at(n + (hash < k ? 0 : 8));
    }
    return 0;
}

// a guest string of printable characters, NUL-terminated before `max`, or 0
static const char *guest_str(uint64_t s, size_t max)
{
    if (!s || !mapped(s, max)) return 0;
    const char *v = (const char *)mkw_guest_ptr(s);
    size_t len = strnlen(v, max);
    if (!len || len >= max) return 0;
    for (size_t i = 0; i < len; ++i) if (v[i] < 33 || v[i] > 126) return 0;
    return v;
}

// "CommonCharaIcon_" + the variant of the design set, or 0. The variant is the end of the set's own resource path
// ("Gyml/PartsDesignSetEx/Driver_<variant>_00", found among its first fields, so no field offset is assumed); 1.9.0
// also keeps the bare name at +0x148: when that is there it must agree, or nothing is bound.
static int icon_name(uint32_t hash, char *out, size_t size)
{
    static const char dir[] = "Gyml/PartsDesignSetEx/";
    uint64_t set = design_set(hash);
    if (!set || (set & 7) || !mapped(set, 0x200)) return 0;
    const char *v = 0;
    for (int i = 0; i < 0x200 / 8; ++i) {
        const char *s = guest_str(rd64(set + (uint64_t)i * 8), 80);
        if (!s || strncmp(s, dir, sizeof dir - 1) || strncmp(s + sizeof dir - 1, "Driver_", 7)) continue;
        if (v && strcmp(v, s + sizeof dir - 1)) return 0;   // two different paths: not the object we think
        v = s + sizeof dir - 1;
    }
    if (!v || strlen(v) >= 40) return 0;
    const char *n = guest_str(rd64(set + 0x148), 40);
    if (n && !strncmp(n, "Driver_", 7) && strcmp(n, v)) return 0;
    return snprintf(out, size, "CommonCharaIcon_%s", v) < (int)size;
}

// a racer icon texture (+0x20: its name, inline, NUL-terminated within 48 bytes) whose name is `name` (exact) or
// starts with it
static int icon_is(uint64_t t, const char *name, int exact)
{
    if (!t || (t & 7) || !mapped(t, 0x60) || rd64(t) != main_base + prof->icon_tex_vt) return 0;
    const char *n = (const char *)mkw_guest_ptr(t + 0x20);
    size_t len = strlen(name);
    if (len >= 48 || memcmp(n, name, len)) return 0;
    return !exact || n[len] == 0;
}
static int icon_named(uint64_t t, const char *name) { return icon_is(t, name, 1); }

// the loaded texture of that name, searched near the icon textures already seen (they share one allocation area);
// only when exactly one has it, so a leftover copy can never be taken for the live one
static uint64_t icon_find(uint64_t seed, const char *name)
{
    if (!seed) return 0;
    uint64_t lo = (seed & ~0xffffull) - 0x10000, hi = (seed & ~0xffffull) + 0x20000, found = 0;
    for (uint64_t page = lo; page < hi; page += 0x1000) {
        if (!mapped(page, 0x1000)) continue;
        for (uint64_t a = page; a < page + 0x1000; a += 16)
            if (rd64(a) == main_base + prof->icon_tex_vt && icon_named(a, name)) {
                if (found) return 0;
                found = a;
            }
    }
    return found;
}

// after the game's update of a control: its portrait gets the texture of the shown racer's current appearance
static void portrait_fix(MkwCpu *c, Panel *p, uint64_t ctrl, int toma)
{
    uint64_t pane = p->leaf[toma ? LEAF_V_ICON : LEAF_A_ICON];
    uint64_t mat = pane && mapped(pane + 0xd8, 8) ? rd64(pane + 0xd8) : 0;
    if (!mat || (mat & 7) || !mapped(mat + 0x78, 8)) return;
    uint64_t cur = rd64(mat + 0x78);
    if (icon_is(cur, "CommonCharaIcon_", 0)) p->icon_seed = cur;
    int32_t r = rd32(ctrl + (toma ? HIT_VICTIM : DMG_ATTACKER));
    __typeof__(p->want[0]) *w = &p->want[toma];
    if (!w->set || w->racer != r || w->t0 != p->t0) {   // another racer or a new notice: look again
        w->set = 1; w->racer = r; w->t0 = p->t0; w->tex = 0; w->seed = 0; w->name[0] = 0; w->logged = 0;
        uint64_t list = r >= 0 ? racer_list(c, ctrl) : 0;
        if (list && r < rd32(list + 8)) {
            uint64_t e = rd64(list + 0x10) + (uint64_t)r * 0xd8;
            if (readable(e)) icon_name((uint32_t)rd32(e + 0x58), w->name, sizeof w->name);
        }
    }
    if (w->name[0] && !w->tex && w->seed != p->icon_seed) {   // look in the icon area again only once more of it is known
        w->seed = p->icon_seed;
        w->tex = icon_find(w->seed, w->name);
#ifdef HN_DEV
        if (DEV_LOG(1)) api->log("portrait: %s racer %d resolves %s -> %llx", toma ? "TOMA" : "AY", r, w->name,
                                 (unsigned long long)w->tex);
#endif
        if (verbose && !w->tex && w->seed)
            api->log("portrait: %s racer %d: %s not found, the game's portrait stays", toma ? "TOMA" : "AY", r, w->name);
    }
    if (w->tex && cur != w->tex && icon_named(w->tex, w->name)) {
        wr64(mat + 0x78, w->tex);
        // once the notice is in, a different texture is the game's miss (before, it is the previous notice's)
        if (verbose && !w->logged && p->t0 >= 0 && now_s() - p->t0 > 0.1) {
            w->logged = 1;
            const char *was = icon_is(cur, "", 0) ? (const char *)mkw_guest_ptr(cur + 0x20) : "?";
            api->log("portrait: %s racer %d shows %s (the game had %.48s)", toma ? "TOMA" : "AY", r, w->name, was);
        }
    }
}

#ifdef HN_DEV
// research (MKW_HIT_NOTIFICATIONS_LOG=2): which words of the racer list entries change during a race (outfit changes by
// food, Kamek), and what the portrait helper (ctrl+0x360, entry copy at +0x2b0) holds when a notice opens
static uint32_t entry_snap[32][0xd8 / 4];
static uint64_t tex_seed;   // a racer icon texture seen bound to a portrait: the racer icon table is around it
static int mapped(uint64_t a, size_t n);
static void tex_table_dump(const char *why)
{
    if (!tex_seed) return;
    uint64_t vt = rd64(tex_seed);
    for (uint64_t a = (tex_seed & ~0xfffull) - 0x8000; a < (tex_seed & ~0xfffull) + 0x10000; a += 8) {
        if (!mapped(a, 0x60) || rd64(a) != vt) continue;
        const char *n = (const char *)mkw_guest_ptr(a + 0x20);
        if (strncmp(n, "CommonCharaIcon", 15)) continue;
        api->log("textable %s %llx id %llx %.48s", why, (unsigned long long)a, (unsigned long long)rd64(a + 8), n);
    }
}
// research (1.9.0): the game's hash -> object tree used by main+0x4e20e0 for the appearance hash (+0x58)
static uint64_t hash_obj(uint32_t hash)
{
    uint64_t g = ptr_at(main_base + 0x3700b78), p = g ? ptr_at(g) : 0, q = p ? ptr_at(p + 0x20) : 0, r = q ? ptr_at(q + 8) : 0;
    uint64_t n = r ? ptr_at(r + 0x28) : 0;
    for (int i = 0; n && i < 64 && readable(n); ++i) {
        uint32_t k = (uint32_t)rd32(n + 0x18);
        if (hash < k) n = ptr_at(n);
        else if (hash > k) n = ptr_at(n + 8);
        else return ptr_at(n + 0x20);
    }
    return 0;
}
static void hash_dump(uint32_t hash)
{
    uint64_t o = hash_obj(hash);
    api->log("hashobj %x -> %llx", hash, (unsigned long long)o);
    if (!o || !mapped(o, 0x200)) return;
    for (int w = 0; w < 0x200 / 8; ++w) {   // strings one pointer away (and two, through a {ptr,len} pair)
        uint64_t s = rd64(o + (uint64_t)w * 8);
        if (!s || !mapped(s, 32)) continue;
        const char *cs = (const char *)mkw_guest_ptr(s);
        int ok = 1;
        for (int i = 0; i < 4; ++i) if (cs[i] < 32 || cs[i] > 126) ok = 0;
        if (ok) api->log("hashobj %x +%x: \"%.60s\"", hash, w * 8, cs);
        uint64_t s2 = mapped(s, 8) ? rd64(s) : 0;
        if (s2 && mapped(s2, 32)) {
            const char *c2 = (const char *)mkw_guest_ptr(s2);
            int ok2 = 1;
            for (int i = 0; i < 4; ++i) if (c2[i] < 32 || c2[i] > 126) ok2 = 0;
            if (ok2) api->log("hashobj %x +%x->: \"%.60s\"", hash, w * 8, c2);
        }
    }
}
static int redump;
static void entry_trace(MkwCpu *c, uint64_t ctrl, const char *why)
{
    if (redump > 0 && !strcmp(why, "change")) { --redump; tex_table_dump("after +58 change"); }   // async loads
    uint64_t list = racer_list(c, ctrl);
    if (!list) return;
    int n = rd32(list + 8);
    for (int r = 0; r < n && r < 32; ++r) {
        uint64_t e = rd64(list + 0x10) + (uint64_t)r * 0xd8;
        if (!readable(e)) continue;
        char line[900]; size_t len = 0;
        for (int w = 0x40 / 4; w < 0xd8 / 4; ++w) {
            uint32_t v = (uint32_t)rd32(e + (uint64_t)w * 4);
            if (v != entry_snap[r][w] && len < sizeof line - 40)
                len += (size_t)snprintf(line + len, sizeof line - len, " +%02x:%x>%x", w * 4, entry_snap[r][w], v);
            entry_snap[r][w] = v;
        }
        if (len && strstr(line, " +58:") && !strstr(line, " +58:0>")) { tex_table_dump("at +58 change"); redump = 3; }
        if (len) {
            SYSTEMTIME st;
            GetLocalTime(&st);
            api->log("entry %02d:%02d:%02d %s racer %d:%s", st.wHour, st.wMinute, st.wSecond, why, r, line);
        }
    }
}
static int mapped(uint64_t a, size_t n);
static void helper_trace(uint64_t ctrl, int toma, int32_t shown)
{
    uint64_t h = ptr_at(ctrl + 0x360);
    if (!readable(h) || !mapped(h + 0x2b0, 0xe0) || !mapped(h + 0x388, 4)) {
        api->log("helper %s: none", toma ? "TOMA" : "AY");
        return;
    }
    uint64_t e = h + 0x2b0;
    char name[24] = {0};
    uint64_t s = ptr_at(e);
    if (s && !mapped(s, 48)) s = 0;
    for (int i = 0; s && i < 23; ++i) { uint16_t ch = (uint16_t)(rd32(s + (uint64_t)i * 2) & 0xffff); if (!ch) break; name[i] = ch < 128 ? (char)ch : '?'; }
    api->log("helper %s shown %d: name %s +50 %x +54 %x +58 %x +5c %x +60 %x +64 %x +68 %x dirty %x h388 %x", toma ? "TOMA" : "AY",
             shown, name, rd32(e + 0x50), rd32(e + 0x54), rd32(e + 0x58), rd32(e + 0x5c), rd32(e + 0x60), rd32(e + 0x64),
             rd32(e + 0x68), rd32(e + 0xd4), rd32(h + 0x388) & 0xffff);
}
#endif

static void notice_update(MkwCpu *c, int toma)
{
    uint64_t ctrl = c->x[0];
    uint64_t now = GetTickCount64();
#ifdef HN_DEV
    if (DEV_LOG(1) && toma) {
        static uint64_t next_snap;
        if (now >= next_snap) { next_snap = now + 2000; entry_trace(c, ctrl, "change"); }
    }
#endif
    if (!readable(ctrl) || (ctrl & 7)) return;
    uint64_t part = ptr_at(ptr_at(ctrl + CTRL_LAYOUT) + LAYOUT_PART);
    if (!part || rd8(part + PART_ACTIVE) != 1) return;
    Panel *p = panel_for(c, ctrl, toma);
    // a HUD built again at the same address (another race, another mode): its panes are new, so the panel is too
    uint64_t root_now = ptr_at(ptr_at(ctrl + CTRL_ROOT_WRAPPER) + WRAPPER_PANE);
    if (p->ready && p->part[toma] && root_now && p->part[toma] != root_now) {
        if (verbose) api->log("hit-notifications: panel %d has a new HUD", p->player);
        p->ready = 0;
    }
    if (!p->ready && p->ctrl[0] && p->ctrl[1]) panel_init(p);

    // 1. outside a battle the plugin is the source of the notices
    if (!in_battle(now) && hits.count != p->cursor[toma].seen) {
        int32_t me = player_racer(c, p->player);
        HnHit hit;
        lock();
        int got = hn_take(&hits, &p->cursor[toma], toma, me, now, &hit);
        unlock();
        if (got) {
            int32_t ta = racer_team(c, ctrl, hit.attacker), tv = racer_team(c, ctrl, hit.victim);
            if (ta > 0 && ta == tv) {   // team play: no notice between team mates, as in a battle
                if (verbose) api->log("notice: skipped, racers %d and %d are team mates (team %d)", hit.attacker, hit.victim, ta);
                got = 0;
            }
        }
        if (got) {
            set_pending(c, ctrl, toma, toma ? hit.victim : hit.attacker, me);
            if (verbose) api->log("notice: %s racer %d -> racer %d (panel %d)", toma ? "TOMA" : "AY", hit.attacker,
                                  hit.victim, p->player);
        }
    }
    if (p->ready != 1) {
        if (toma) pane_show(ptr_at(ptr_at(ctrl + CTRL_ROOT_WRAPPER) + WRAPPER_PANE), 1);   // phase A: ¡TOMA! visible
        return;
    }
    // 2. a pending notice on this control (the plugin's or, in a battle, the game's) makes it the primary one; the
    //    other control of the panel then shows the panel's own racer on the other side of the arrow
    int pending = rd8(ctrl + (toma ? HIT_PENDING : DMG_PENDING)) == 1;
    int32_t shown = rd32(ctrl + (toma ? HIT_VICTIM : DMG_ATTACKER));
    int32_t check = rd32(ctrl + (toma ? HIT_ATTACKER : DMG_VICTIM));
    // the secondary half shows the panel's own racer (shown == checked); a real notice never does, so a pending
    // secondary still waiting to be taken by the game is not mistaken for a new notice
    if (pending && shown != check) {
        // the same racer again counts as new once the last pair has closed (a later hit by the same racer)
        int open = p->arming || (p->t0 >= 0 && now_s() - p->t0 < T_CLOSE);
        if (p->mode != (toma ? MODE_TOMA : MODE_AY) || p->shown[toma] != shown || !open) {
            p->mode = toma ? MODE_TOMA : MODE_AY;
            p->shown[toma] = shown;
            p->secondary = !toma;
            p->secondary_racer = check;   // the panel's racer: attacker of a ¡TOMA!, victim of an ¡AY!
            // a new pair starts its staged entrance; one arriving over an open pair keeps it on screen
            double tn = now_s();
            if (p->t0 >= 0 && tn - p->t0 < T_CLOSE) p->t0 = tn - (stage_in[G_HEADER] + T_FADE);
            else { p->t0 = -1; p->arming = 1; p->arm_t = tn; }
            if (verbose) api->log("pair: %s shows racer %d (panel racer %d)%s", toma ? "TOMA" : "AY", shown, check,
                                  in_battle(now) ? " from the battle" : "");
        }
    } else if (!pending && p->secondary == toma) {
        set_pending(c, ctrl, toma, p->secondary_racer, p->secondary_racer);
        p->shown[toma] = p->secondary_racer;
        p->secondary = -1;
    }
#ifdef HN_DEV
    if (DEV_LOG(1) && p->t0 >= 0) {   // what each half shows once the pair is in
        static double traced[8][2];
        int pi = (int)(p - panels);
        if (traced[pi][toma] != p->t0 && now_s() - p->t0 > 0.6) {
            traced[pi][toma] = p->t0;
            helper_trace(ctrl, toma, rd32(ctrl + (toma ? HIT_VICTIM : DMG_ATTACKER)));
            if (toma) entry_trace(c, ctrl, "at-notice");
        }
    }
#endif
    // 3. the arrow glyph, once per HUD (a guest call)
    if (p->arrow && !p->arrow_set) {
        uint64_t saved[8], sp;
        memcpy(saved, c->x, sizeof saved);
        uint64_t g = scratch_take(c, 4, &sp);
        wr32(g, 0x2192);   // "→", NUL-terminated UTF-16
        api->call(c, FN(set_text), 3, p->arrow_text, (uint64_t)0xffffffffu, g);
        c->sp = sp;
        memcpy(c->x, saved, sizeof saved);
        p->arrow_set = 1;
    }
    // 4. one pair, one lifetime: the Damaged half stays open 60 frames, the Hit half 120. While both are open the
    //    Damaged timer follows the Hit one at half speed, so both halves close together.
    //    Both timers follow the wall clock, so the pair lasts the same at 30 and 60 fps and closes at T_CLOSE, when
    //    the plugin's fade has already hidden it.
    if (p->t0 >= 0) {
        double t = now_s() - p->t0;
        int32_t f = (int32_t)(t / T_CLOSE * 120);
        if (f > 120) f = 120;
        if (toma && rd32(ctrl + 0x230) == 0) wr32(ctrl + 0x234, f);
        if (!toma && rd32(ctrl + 0x238) == 0) wr32(ctrl + 0x23c, f / 2);
    }
    if (DEV_LOG(2) && p->mode == MODE_TOMA && !toma) {   // research: the Damaged half of a ¡TOMA!
        static int n; static int32_t last_state = -9;
        int32_t st = rd32(ctrl + 0x238);
        if (st != last_state || (++n % 20) == 0)
            api->log("trace dmg state %d timer %d pending %d shown %d check %d inout a=%u t0=%.3f", st, rd32(ctrl + 0x23c),
                     rd8(ctrl + DMG_PENDING), rd32(ctrl + DMG_ATTACKER), rd32(ctrl + DMG_VICTIM),
                     p->dmg_inout ? rd8(p->dmg_inout + PANE_ALPHA) : 0, p->t0 >= 0 ? now_s() - p->t0 : -1.0);
        last_state = st;
    }
    // 5. the placement, every frame
    panel_layout(p);
}

// The two controls' bodies (N_InOut_03, N_InOut_01) fade in and out with their own In and Out animations, which differ
// in length and delay between the controls. With their "influenced alpha" flag (+0x58 bit 1) off, the plugin's staged
// fade of the leaves alone decides what is seen; the scales still animate and are matched by the placement.
// Impact: once the pair is in (attacker, arrow, victim, header), the attacker's portrait gives a short damped pop with a
// slight horizontal shake, then the victim's, so it reads "A hits B". Only the portrait leaves move: the placement
// references (N_CharaIcon_00), names and arrow stay put. Applied after the control's own animation, every frame of the
// pop; the layout values come back exactly when it ends. Smaller in split screen.
#define T_POP 0.24f
// The attacker pops once the pair is fully in (T_POP_MIN) and its portrait has settled after the Damaged part's own In
// bounce (same placement two frames running; at low frame rates this takes longer), at the latest at T_POP_MAX; the
// victim follows T_POP_GAP later.
#define T_POP_MIN 0.50f
#define T_POP_MAX 1.00f
#define T_POP_GAP 0.14f
static void impact_pop(Panel *p, int toma)
{
    int side = toma;   // the Hit control holds the victim, the Damaged one the attacker
    double t = p->t0 >= 0 ? now_s() - p->t0 : -1;
    if (p->pop_ref != p->t0) {   // a new pair (or none): nothing started yet
        p->pop_ref = p->t0;
        p->pop_start[0] = p->pop_start[1] = -1;
        p->pop_settle = 0;
    }
    if (side == 0 && p->pop_start[0] < 0 && t >= T_POP_MIN) {
        Glb g;
        if (glb_mtx(p->dmg_icon, &g)) {
            int still = fabsf(g.s - p->pop_last[0]) < 0.005f && fabsf(g.y - p->pop_last[1]) < 0.5f;
            p->pop_settle = still ? p->pop_settle + 1 : 0;
            p->pop_last[0] = g.s; p->pop_last[1] = g.y;
        }
        if (p->pop_settle >= 2 || t >= T_POP_MAX) p->pop_start[0] = (float)t;
    }
    if (side == 1 && p->pop_start[1] < 0 && p->pop_start[0] >= 0 && t >= p->pop_start[0] + T_POP_GAP)
        p->pop_start[1] = (float)t;
    float u = p->pop_start[side] >= 0 ? (float)((t - p->pop_start[side]) / T_POP) : -1;
    int on = t >= 0 && u >= 0 && u < 1;
    if (!on && !p->popped[side]) return;
    int small = p->root_w < 1900 || p->root_h < 1000;
    float k = on ? sinf(u * 3.14159265f * 2.5f) * (1 - u) : 0;   // two rebounds, dying out
    float amp_s = small ? 0.08f : 0.12f, amp_x = small ? 2.5f : 4.0f;
    for (int n = 0; n < 2; ++n) {
        uint64_t q = p->pop_pane[side][n];
        if (!q) continue;
        const float *b = p->pop_base[side][n];
        float sc = b[2] * (1 + amp_s * (k > 0 ? k : 0.5f * k));
        pane_scale(q, sc, sc);
        pane_xy(q, b[0] + amp_x * sinf(u * 3.14159265f * 4) * (1 - u) * (on ? 1 : 0), b[1]);
        if (DEV_LOG(0) && n == 0)
            api->log("pop side %d u %.2f t %.3f set s %.3f x %.1f | glb s %.3f (%.1f,%.1f) base (%.1f,%.1f) %.3f size %.0f",
                     side, u, t, sc, pane_f(q, PANE_T), gsc(q), gx(q), gy(q), b[0], b[1], b[2], pane_f(q, PANE_SIZE));
    }
    p->popped[side] = on;
}

static void notice_post(MkwCpu *c, int toma)
{
    uint64_t ctrl = c->x[0];
    Panel *p = NULL;
    for (int i = 0; i < npanels; ++i) if (panels[i].ctrl[toma] == ctrl) p = &panels[i];
    if (!p || p->ready != 1) return;
    uint64_t body = toma ? p->hit_inout : p->dmg_inout;
    if (body) wr8(body + PANE_FLAG, (uint8_t)(rd8(body + PANE_FLAG) & ~0x02));
    portrait_fix(c, p, ctrl, toma);
#ifdef HN_DEV
    if (DEV_LOG(1) && p->t0 >= 0) {   // research: the portrait panes as the game left them after its own update
        static double traced[8][2];
        int pi = (int)(p - panels);
        double t = now_s() - p->t0;
        if (traced[pi][toma] != p->t0 && t > 0.7) {
            traced[pi][toma] = p->t0;
            int k0 = toma ? LEAF_V_ICON : LEAF_A_ICON;
            uint64_t a = p->leaf[k0], b = p->leaf[k0 + 1];
            {   // shown name and the shown racer's current entry (appearance hashes, transformed bit 0x80 of +0xd0)
                int32_t r = rd32(ctrl + (toma ? HIT_VICTIM : DMG_ATTACKER));
                uint64_t tn = toma ? p->hit_tname : p->dmg_tname, buf = tn ? ptr_at(tn + 0x200) : 0;
                char nm[24] = {0};
                for (int i = 0; buf && mapped(buf, 46) && i < 23; ++i) {
                    uint16_t ch = (uint16_t)(rd32(buf + (uint64_t)i * 2) & 0xffff);
                    if (!ch) break;
                    nm[i] = ch < 128 ? (char)ch : '?';
                }
                uint64_t list = racer_list(c, ctrl), e = list && r >= 0 && r < rd32(list + 8) ? rd64(list + 0x10) + (uint64_t)r * 0xd8 : 0;
                SYSTEMTIME st;
                GetLocalTime(&st);
                api->log("shown %02d:%02d:%02d %s panel %d racer %d game-used %d name '%s' entry +58 %x +68 %x +88 %x +d0 %x",
                         st.wHour, st.wMinute, st.wSecond, toma ? "TOMA" : "AY", p->player, r,
                         rd32(ctrl + (toma ? 0x2b8 : 0x2c0)), nm,
                         e ? rd32(e + 0x58) : 0, e ? rd32(e + 0x68) : 0, e ? rd32(e + 0x88) : 0, e ? rd32(e + 0xd0) : 0);
            }
            api->log("icons %s panel %d racer %d: _00 flags %02x alpha %u base %u mat %llx | _01 flags %02x alpha %u base %u mat %llx",
                     toma ? "TOMA" : "AY", p->player, rd32(ctrl + (toma ? HIT_VICTIM : DMG_ATTACKER)),
                     a ? rd8(a + PANE_FLAG) : 0, a ? rd8(a + PANE_ALPHA) : 0, p->leaf_base[k0],
                     (unsigned long long)(a && mapped(a + 0xd8, 8) ? rd64(a + 0xd8) : 0), b ? rd8(b + PANE_FLAG) : 0, b ? rd8(b + PANE_ALPHA) : 0,
                     p->leaf_base[k0 + 1], (unsigned long long)(b && mapped(b + 0xd8, 8) ? rd64(b + 0xd8) : 0));
            uint64_t m = a && mapped(a + 0xd8, 8) ? rd64(a + 0xd8) : 0;
            if (m && mapped(m + 0x78, 8)) {   // the portrait's bound texture (material +0x78) and its name
                uint64_t tx = rd64(m + 0x78);
                char tn[64] = {0};
                if (tx && mapped(tx + 0x20, 64)) memcpy(tn, mkw_guest_ptr(tx + 0x20), 63);
                if (!tex_seed && !strncmp(tn, "CommonCharaIcon", 15)) { tex_seed = tx; tex_table_dump("first"); }
                {   // the appearance hash of each racer shown, once
                    static uint32_t done[64]; static int nd;
                    uint64_t l2 = racer_list(c, ctrl);
                    int32_t rr = rd32(ctrl + (toma ? HIT_VICTIM : DMG_ATTACKER));
                    uint32_t hh = l2 && rr >= 0 && rr < rd32(l2 + 8) ? (uint32_t)rd32(rd64(l2 + 0x10) + (uint64_t)rr * 0xd8 + 0x58) : 0;
                    int seen = 0;
                    for (int i = 0; i < nd; ++i) if (done[i] == hh) seen = 1;
                    if (hh && !seen && nd < 64 && !strcmp(prof->game, "1.9.0")) { done[nd++] = hh; hash_dump(hh); }
                }
                api->log("tex %s racer %d: %llx '%s'", toma ? "TOMA" : "AY", rd32(ctrl + (toma ? HIT_VICTIM : DMG_ATTACKER)),
                         (unsigned long long)tx, tn);
            }
        }
    }
#endif
    impact_pop(p, toma);
}

static void toma_update(MkwCpu *c)
{
    uint64_t ctrl = c->x[0];
    uint64_t t0 = cost_begin();
    notice_update(c, 1);
    cost_end(t0);
    api->call_original(c);
    c->x[0] = ctrl;
    notice_post(c, 1);
}
static void ay_update(MkwCpu *c)
{
    uint64_t ctrl = c->x[0];
    uint64_t t0 = cost_begin();
    notice_update(c, 0);
    cost_end(t0);
    api->call_original(c);
    c->x[0] = ctrl;
    notice_post(c, 0);
}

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
    for (size_t i = 0; i < prof->ncode; ++i) {
        uint32_t w;
        uint32_t off = prof->code[i].offset;
        if (!mapped(main_base + off, 4)) {
            api->log("hit-notifications: main+%x is not readable", off);
            return 0;
        }
        memcpy(&w, mkw_guest_ptr(main_base + off), 4);
#ifdef HN_TEST_OTHER_BUILD   // test only: behave as on a game build whose code differs
        w ^= 1;
#endif
        if (w != prof->code[i].word) {
            api->log("hit-notifications: code differs at main+%x (%08x, expected %08x)", off, w, prof->code[i].word);
            return 0;
        }
    }
    for (size_t i = 0; i < prof->nslots; ++i) {
        if (!mapped(main_base + prof->slots[i].slot, 8)) return 0;
        if (rd64(main_base + prof->slots[i].slot) != main_base + prof->slots[i].target) {
            api->log("hit-notifications: vtable slot main+%x differs", prof->slots[i].slot);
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
    const struct { uint32_t fn; MkwGuestFn hook; } hooks[] = {
        {prof->kart_update, kart_update}, {prof->hit_calc, toma_update}, {prof->dmg_calc, ay_update},
        {prof->battle_balloon, battle_rule_update}, {prof->battle_coin, battle_rule_update},
    };
    for (size_t i = 0; i < sizeof hooks / sizeof hooks[0]; ++i) {
        if (!api->override_address(main_base + hooks[i].fn, hooks[i].hook)) {
            // Overrides installed so far only add notices; the game stays playable without the rest.
            api->log("hit-notifications: hook refused at main+%x", hooks[i].fn);
            api->notice("Hit Notifications could not start. The mod is off.", 10);
            return;
        }
    }
#ifdef HN_EXPERIMENTAL_BLOOPER
    if (!prof->gesso_slot || rd64(FN(gesso_slot)) != FN(gesso_calc) || !api->override_address(FN(gesso_calc), gesso_calc))
        api->log("hit-notifications: Blooper actor unavailable (ink not attributed)");
#endif
    if (!api->override_address(FN(item_msg), item_msg))
        api->log("hit-notifications: item messages unavailable (lightning and Boo not attributed)");
    api->log("hit-notifications %s: active for Mario Kart World %s (mkw-recomp %s)", HN_VERSION, api->game_version,
             api->port_version);
}
#ifdef HN_DEV
// development only (MKW_HIT_NOTIFICATIONS_MIRROR=1): players 2 to 4 press what player 1 presses, so one scripted
// controller drives a split-screen test
static atomic_ullong mirror_buttons;
static void mirror_pad(MkwPad *pad, void *user)
{
    (void)user;
    if (pad->player == 0) atomic_store(&mirror_buttons, pad->buttons);
    else if (pad->player < 4) pad->buttons |= atomic_load(&mirror_buttons);
}

#endif

MKW_PLUGIN_EXPORT int mkw_plugin_init(const MkwPluginApi *runtime, uint32_t version, const char **message)
{
    if (version < 1 || runtime->size < offsetof(MkwPluginApi, notice) + sizeof runtime->notice) {
        *message = "Hit Notifications needs a newer MKW Recomp.";
        return 1;
    }
    prof = NULL;
    for (size_t i = 0; runtime->game_version && i < HN_N(profiles); ++i)
        if (!strcmp(runtime->game_version, profiles[i].game)) prof = &profiles[i];
    if (!prof) {
        *message = "Hit Notifications needs Mario Kart World 1.8.0 or 1.9.0.";
        return 1;
    }
    api = runtime;
    hn_reset(&hits);
    // MKW_HIT_NOTIFICATIONS_LOG=1 in the environment: one log line per hit and per notice shown.
    const char *v = getenv("MKW_HIT_NOTIFICATIONS_LOG");
    verbose = v ? atoi(v) : 0;
#ifndef HN_DEV
    if (verbose > 1) verbose = 1;
#else
    const char *rs = getenv("MKW_HIT_NOTIFICATIONS_RESEARCH");
    research = rs && *rs == '1';
    const char *mi = getenv("MKW_HIT_NOTIFICATIONS_MIRROR");
    if (mi && *mi == '1' && runtime->size >= offsetof(MkwPluginApi, input_filter) + sizeof runtime->input_filter)
        api->input_filter(mirror_pad, NULL);
    const char *nf = getenv("MKW_HIT_NOTIFICATIONS_NO_SHOWN_FIX");
    no_shown_fix = nf && *nf == '1';
    const char *d = getenv("MKW_HIT_NOTIFICATIONS_DEMO");
    demo = d ? atoi(d) : 0;
    if (demo < 0 || demo > 4) demo = 0;
#endif
    const char *st = getenv("MKW_HIT_NOTIFICATIONS_STYLE");
    hybrid = !(st && !strcmp(st, "native"));
    api->on_game_loaded(loaded, NULL);
    return 0;
}
