// Research probe (not shipped): logs the battle rules' hit handlers with their guest call stacks.
// Mario Kart World 1.8.0 only. Every address is verified against its vtable slot before hooking.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdatomic.h>

#include "mkw_plugin.h"
#include <windows.h>

static const MkwPluginApi *api;
static uint64_t main_base;
static atomic_int budget = 3000;

static uint64_t u64(uint64_t a) { uint64_t v; memcpy(&v, mkw_guest_ptr(a), 8); return v; }

static int in_main(uint64_t a) { return a >= main_base && a < main_base + 0x2bb0000; }

static void stack_line(MkwCpu *c, char *out, size_t cap)
{
    size_t n = 0;
    uint64_t fp = c->x[29];
    n += (size_t)snprintf(out + n, cap - n, "lr=main+%llx", (unsigned long long)(c->x[30] - main_base));
    for (int i = 0; i < 14 && fp && n + 24 < cap; ++i) {
        if (fp & 7) break;
        uint64_t lr = u64(fp + 8) & 0x0000ffffffffffffull;   // strip a PAC signature, if any
        uint64_t next = u64(fp);
        if (!in_main(lr)) break;
        n += (size_t)snprintf(out + n, cap - n, " <%llx", (unsigned long long)(lr - main_base));
        if (next <= fp) break;
        fp = next;
    }
}

static void dump(const char *tag, uint64_t a, int bytes)
{
    if (!a || a < 0x10000) return;
    char line[1400];
    size_t n = (size_t)snprintf(line, sizeof line, "%s @%llx:", tag, (unsigned long long)a);
    for (int i = 0; i < bytes && n + 12 < sizeof line; i += 4) {
        uint32_t v;
        memcpy(&v, mkw_guest_ptr(a + (uint64_t)i), 4);
        n += (size_t)snprintf(line + n, sizeof line - n, " %08x", v);
    }
    api->log("%s", line);
}

static void report(const char *what, MkwCpu *c)
{
    if (atomic_fetch_sub(&budget, 1) <= 0) return;
    char st[512];
    stack_line(c, st, sizeof st);
    api->log("probe %s x0=%llx x1=%llx x2=%llx x3=%llx | %s", what, (unsigned long long)c->x[0],
             (unsigned long long)c->x[1], (unsigned long long)c->x[2], (unsigned long long)c->x[3], st);
    dump("probe   x1", c->x[1], 0x60);
}

static void coin_hit(MkwCpu *c) { report("coin.slot18", c); api->call_original(c); }
static void balloon_hit(MkwCpu *c) { report("balloon.slot18", c); api->call_original(c); }
static void coin_msg(MkwCpu *c) { report("coin.slot17", c); api->call_original(c); }
static void balloon_msg(MkwCpu *c) { report("balloon.slot17", c); api->call_original(c); }
static _Thread_local int damaged_flag;
static void damaged_by(MkwCpu *c)
{
    damaged_flag = 1;
    int32_t who = -2;
    if (c->x[1] > 0x10000) memcpy(&who, mkw_guest_ptr(c->x[1]), 4);
    api->log("probe damaged_by attacker=%d this=%llx", who, (unsigned long long)c->x[0]);
    report("damaged_by", c);
    dump("probe   this", c->x[0], 0x120);
    api->call_original(c);
}

static int readable(uint64_t a) { return a > 0x10000 && a < 0x0001000000000000ull && !(a & 7); }

typedef struct { int32_t victim, attacker, type; uint32_t seq; } HitEvent;
static HitEvent events[64];
static atomic_uint ev_head;
static void push_event(int32_t victim, int32_t attacker, int32_t type)
{
    unsigned h = atomic_fetch_add(&ev_head, 1);
    HitEvent *e = &events[h % 64];
    e->victim = victim; e->attacker = attacker; e->type = type;
    atomic_thread_fence(memory_order_release);
    e->seq = h + 1;
}

typedef struct { uint64_t r; int32_t type, attacker; } Track;
static Track track[64];
static atomic_flag track_lock = ATOMIC_FLAG_INIT;

static void kart_calc(MkwCpu *c)
{
    damaged_flag = 0;
    uint64_t a = c->x[0];
    api->call_original(c);
    uint64_t k = readable(a) ? u64(a + 0x48) : 0, p = readable(k) ? u64(k + 0x88) : 0;
    uint64_t s = readable(p) ? u64(p + 0x160) : 0;
    uint64_t owner = readable(s) ? u64(s + 0x10) : 0, t = readable(s) ? u64(s + 0x18) : 0;
    uint64_t r = readable(t) ? u64(t + 0x150) : 0;
    static atomic_int dbg = 6;
    if (atomic_fetch_sub(&dbg, 1) > 0)
        api->log("probe chain a=%llx k=%llx p=%llx s=%llx owner=%llx t=%llx r=%llx", (unsigned long long)a,
                 (unsigned long long)k, (unsigned long long)p, (unsigned long long)s, (unsigned long long)owner,
                 (unsigned long long)t, (unsigned long long)r);
    if (!readable(owner) || !readable(r)) return;
    int32_t idx, type, sub, attacker;
    memcpy(&idx, mkw_guest_ptr(owner + 0x10), 4);
    memcpy(&type, mkw_guest_ptr(r + 0x20), 4);
    memcpy(&sub, mkw_guest_ptr(r + 0x24), 4);
    memcpy(&attacker, mkw_guest_ptr(r + 0x28), 4);
    while (atomic_flag_test_and_set(&track_lock)) {}
    int i;
    for (i = 0; i < 64 && track[i].r && track[i].r != r; ++i) {}
    int changed = 0; int32_t old = -9, olda = -9;
    if (i < 64) {
        if (!track[i].r) { track[i].r = r; track[i].type = -1; track[i].attacker = -1; }
        old = track[i].type; olda = track[i].attacker;
        changed = old != type || olda != attacker;
        track[i].type = type; track[i].attacker = attacker;
    }
    atomic_flag_clear(&track_lock);
    if (changed && type >= 0 && attacker >= 0 && attacker != idx && (old != type || olda != attacker)) push_event(idx, attacker, type);
    if (changed && atomic_fetch_sub(&budget, 1) > 0)
        api->log("probe react racer=%d type %d>%d sub=%d attacker %d>%d r=%llx t=%llx battle=%d", idx, old, type, sub,
                 olda, attacker, (unsigned long long)r, (unsigned long long)t, damaged_flag);
}

typedef struct { uint32_t fn; const char *name; int hit; } UiSlot;
static const UiSlot ui_slots[] = {
    {0xe6ffd0, "hit.s2", 1}, {0xe6ffa0, "hit.s3", 1}, {0x9be740, "hit.s5", 1}, {0xa17b10, "hit.s7", 1}, {0x3689b0, "hit.s9", 1},
    {0xe6fe20, "dmg.s2", 0}, {0xe6fdf0, "dmg.s3", 0}, {0x9be450, "dmg.s5", 0}, {0xa15da0, "dmg.s7", 0}, {0x4f7d90, "dmg.s9", 0},
    {0xc0e120, "dmg.s11", 0},
};
static atomic_uint ui_count[16];
static unsigned consumed_hit, consumed_dmg;
static atomic_int watch_frames[2];

static void ui_slot(MkwCpu *c)
{
    uint64_t self = c->x[0];
    unsigned k;
    for (k = 0; k < sizeof ui_slots / sizeof ui_slots[0]; ++k) if (c->pc == main_base + ui_slots[k].fn) break;
    unsigned n = atomic_fetch_add(&ui_count[k], 1) + 1;
    if (n <= 2 || n % 1800 == 0) {
        char st[512]; stack_line(c, st, sizeof st);
        api->log("probe ui %s n=%u self=%llx tid=%lu | %s", k < 16 ? ui_slots[k].name : "?", n, (unsigned long long)self,
                 (unsigned long)GetCurrentThreadId(), st);
    }
    // deliver on the update-like slot 2 only
    if (k < 16 && (ui_slots[k].fn == 0x3689b0 || ui_slots[k].fn == 0x4f7d90) && readable(self)) {
        int hit = ui_slots[k].hit;
        unsigned head = atomic_load(&ev_head);
        unsigned *consumed = hit ? &consumed_hit : &consumed_dmg;
        if (head - *consumed > 64) *consumed = head - 64;
        uint64_t save[8]; memcpy(save, c->x, sizeof save);
        uint64_t vt = u64(self);
        int32_t panel = (int32_t)api->call(c, u64(vt + 0x98), 1, self);
        memcpy(c->x, save, sizeof save);
        uint64_t pr = api->call(c, main_base + 0x4e9e60, 3, (uint64_t)0, (uint64_t)(uint32_t)panel, (uint64_t)0);
        memcpy(c->x, save, sizeof save);
        int32_t me = -1; if (readable(pr & ~3ull)) memcpy(&me, mkw_guest_ptr(pr), 4);
        while (*consumed != head) {
            HitEvent *e = &events[*consumed % 64];
            ++*consumed;
            static int any = -1;
            if (any < 0) { const char *v = getenv("HITPROBE_ANY"); any = v && *v == '1'; }
            if (!any && (hit ? e->attacker != me : e->victim != me)) continue;
            uint64_t lay = u64(self + 0x48);
            uint8_t active = readable(lay) && readable(u64(lay + 8)) ? *(uint8_t *)mkw_guest_ptr(u64(lay + 8) + 0x4c) : 0;
            int32_t ev_att = any && hit ? me : e->attacker, ev_vic = any && !hit ? me : e->victim;
            if (hit) {
                memcpy(mkw_guest_ptr(self + 0x278), &ev_vic, 4);
                memcpy(mkw_guest_ptr(self + 0x280), &ev_att, 4);
                atomic_thread_fence(memory_order_release);
                *(uint8_t *)mkw_guest_ptr(self + 0x27c) = 1;
            } else {
                memcpy(mkw_guest_ptr(self + 0x280), &ev_att, 4);
                memcpy(mkw_guest_ptr(self + 0x288), &ev_vic, 4);
                atomic_thread_fence(memory_order_release);
                *(uint8_t *)mkw_guest_ptr(self + 0x284) = 1;
            }
            atomic_store(&watch_frames[hit], 150);
            api->log("probe DELIVER %s panel=%d me=%d victim=%d attacker=%d type=%d active=%d", hit ? "TOMA" : "AY", panel, me,
                     e->victim, e->attacker, e->type, active);
        }
    }
    api->call_original(c);
    if (k < 16 && (ui_slots[k].fn == 0x3689b0 || ui_slots[k].fn == 0x4f7d90)) {
        int hit = ui_slots[k].hit;
        int w = atomic_fetch_sub(&watch_frames[hit], 1);
        if (w > 0 && w % 10 == 0) {
            int32_t st, tm; memcpy(&st, mkw_guest_ptr(self + 0x230), 4); memcpy(&tm, mkw_guest_ptr(self + 0x234), 4);
            uint8_t pend = *(uint8_t *)mkw_guest_ptr(self + (hit ? 0x27c : 0x284));
            uint8_t lock = *(uint8_t *)mkw_guest_ptr(self + 0x228 + 0x4c);
            api->log("probe state %s w=%d state=%d timer=%d pending=%d smlock=%d", hit ? "hit" : "dmg", w, st, tm, pend, lock);
        }
    }
}

// Generic component onMessage (base class slot +0x108): log each (hash, receiver vtable) the first times it is seen.
typedef struct { uint32_t hash; uint64_t vt; uint32_t count; } MsgSeen;
static MsgSeen seen[2048];
static int nseen;
static atomic_flag seen_lock = ATOMIC_FLAG_INIT;
static int32_t scratch[8];

static void on_message(MkwCpu *c)
{
    uint64_t msg = c->x[1];
    if (readable(msg & ~7ull) && readable(c->x[0])) {
        uint32_t hash; memcpy(&hash, mkw_guest_ptr(msg + 4), 4);
        uint64_t vt = u64(c->x[0]);
        uint32_t count = 0;
        while (atomic_flag_test_and_set(&seen_lock)) {}
        int i;
        for (i = 0; i < nseen; ++i) if (seen[i].hash == hash && seen[i].vt == vt) break;
        if (i == nseen && nseen < 2048) { seen[nseen].hash = hash; seen[nseen].vt = vt; seen[nseen].count = 0; ++nseen; }
        if (i < 2048) count = ++seen[i].count;
        atomic_flag_clear(&seen_lock);
        if (count <= 3 || (count & (count - 1)) == 0) {
            uint64_t save[8]; memcpy(save, c->x, sizeof save);
            scratch[0] = scratch[1] = scratch[2] = -7;
            int one = (int)(api->call(c, main_base + 0x773010, 2, msg, (uint64_t)(uintptr_t)&scratch[0]) & 1);
            memcpy(c->x, save, sizeof save);
            int two = (int)(api->call(c, main_base + 0x774b40, 3, msg, (uint64_t)(uintptr_t)&scratch[1],
                                      (uint64_t)(uintptr_t)&scratch[2]) & 1);
            memcpy(c->x, save, sizeof save);
            char st[512];
            stack_line(c, st, sizeof st);
            api->log("probe msg %08x vt=main+%llx n=%u one=%d:%d two=%d:%d,%d | %s", hash,
                     (unsigned long long)(vt - main_base), count, one, scratch[0], two, scratch[1], scratch[2], st);
        }
    }
    api->call_original(c);
}

static const struct { uint32_t slot, fn; MkwGuestFn hook; const char *name; } hooks[] = {
    {0x36011a8, 0x50b3e0, on_message, "on_message"},
    {0x36151b8, 0xe6ffd0, ui_slot, "hit.s2"}, {0x36151c0, 0xe6ffa0, ui_slot, "hit.s3"}, {0x36151d0, 0x9be740, ui_slot, "hit.s5"},
    {0x36151e0, 0xa17b10, ui_slot, "hit.s7"}, {0x36151f0, 0x3689b0, ui_slot, "hit.s9"},
    {0x3615100, 0xe6fe20, ui_slot, "dmg.s2"}, {0x3615108, 0xe6fdf0, ui_slot, "dmg.s3"}, {0x3615118, 0x9be450, ui_slot, "dmg.s5"},
    {0x3615128, 0xa15da0, ui_slot, "dmg.s7"}, {0x3615138, 0x4f7d90, ui_slot, "dmg.s9"}, {0x3615148, 0xc0e120, ui_slot, "dmg.s11"},
    {0x3601490, 0x23b6d50, coin_hit, "coin.slot18"},
    {0x3601690, 0x23b8150, balloon_hit, "balloon.slot18"},
    {0x3601488, 0x23b6c30, coin_msg, "coin.slot17"},
    {0x3601688, 0x23b7f60, balloon_msg, "balloon.slot17"},
    {0x3601418, 0x23b5c50, damaged_by, "damaged_by"},
    {0x362fc20, 0x1dede0, kart_calc, "kart_calc"},
};

static void loaded(void *user)
{
    (void)user;
    main_base = api->module_base("main");
    if (!main_base) { api->log("probe: no main"); return; }
    for (unsigned i = 0; i < sizeof hooks / sizeof hooks[0]; ++i) {
        if (u64(main_base + hooks[i].slot) != main_base + hooks[i].fn) {
            api->log("probe: %s slot mismatch, skipped", hooks[i].name);
            continue;
        }
        api->log("probe: %s %s", hooks[i].name,
                 api->override_address(main_base + hooks[i].fn, hooks[i].hook) ? "hooked" : "REFUSED");
    }
}

MKW_PLUGIN_EXPORT int mkw_plugin_init(const MkwPluginApi *runtime, uint32_t version, const char **message)
{
    if (version < 1 || !runtime->game_version || strcmp(runtime->game_version, "1.8.0")) {
        *message = "probe: Mario Kart World 1.8.0 only";
        return 1;
    }
    api = runtime;
    api->log("probe: port %s game %s id %s", api->port_version, api->game_version, api->game_id);
    api->on_game_loaded(loaded, NULL);
    return 0;
}
