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
#include <stdio.h>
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


// ---- game layout (Mario Kart World 1.8.0)
enum {
    KART_OF_UPDATER = 0x48, SIM_HOLDER = 0x88, SIM = 0x160, SIM_OWNER = 0x10, SIM_KART = 0x18, OWNER_RACER = 0x10,
    KART_REACTION = 0x150, REACTION_TYPE = 0x20, REACTION_ATTACKER = 0x28,
    CTRL_LAYOUT = 0x48, LAYOUT_PART = 8, PART_ACTIVE = 0x4c, CTRL_PANEL_PLAYER_SLOT = 0x98,
    HIT_VICTIM = 0x278, HIT_PENDING = 0x27c, HIT_ATTACKER = 0x280,
    DMG_ATTACKER = 0x280, DMG_PENDING = 0x284, DMG_VICTIM = 0x288,
    FN_PANEL_RACER = 0x4e9e60, FN_SET_TEXT = 0x3ea8c0,
};

// ---- development only (MKW_HIT_NOTIFICATIONS_DEMO=1): a made-up hit every few seconds, alternating "¡TOMA!" and
// "¡AY!" for racer 0, to judge the layout quickly. Never evidence that hits are detected.
static int demo;
static const int32_t demo_me = 0;
static void demo_tick(uint64_t now)
{
    static uint64_t next;
    static int n;
    if (now < next) return;
    next = now + 4000;
    int32_t other = 1 + (n % 11);
    lock();
    if (n++ & 1) hn_push(&hits, demo_me, other, 1, now);
    else hn_push(&hits, other, demo_me, 1, now);
    unlock();
}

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

static void pane_xy(uint64_t p, float x, float y)
{
    memcpy(mkw_guest_ptr(p + PANE_T), &x, 4);
    memcpy(mkw_guest_ptr(p + PANE_T + 4), &y, 4);
}
static void pane_scale(uint64_t p, float x, float y)
{
    memcpy(mkw_guest_ptr(p + PANE_S), &x, 4);
    memcpy(mkw_guest_ptr(p + PANE_S + 4), &y, 4);
}
static float pane_f(uint64_t p, int off) { float v; memcpy(&v, mkw_guest_ptr(p + off), 4); return v; }
static void pane_show(uint64_t p, int on)
{
    if (!p) return;
    uint8_t f = rd8(p + PANE_FLAG);
    wr8(p + PANE_FLAG, on ? (uint8_t)(f | 1) : (uint8_t)(f & ~1));
}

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
    float root_w, root_h;
    int mode;
    int32_t shown[2];          // racer shown by each control's last pending notice
    int secondary;             // control that still has to show the panel's own racer, -1 none
    int32_t secondary_racer;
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
    uint64_t racer = api->call(c, main_base + FN_PANEL_RACER, 3, (uint64_t)0, (uint64_t)(uint32_t)player, (uint64_t)0);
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
    p->root_w = pane_f(root, PANE_SIZE);
    p->root_h = pane_f(root, PANE_SIZE + 4);
    p->ready = 1;
    api->log("hit-notifications: panel %d hybrid ready (HUD %.0fx%.0f)", p->player, p->root_w, p->root_h);
    {
        uint64_t w = ptr_at(p->ctrl[1] + 0x1c0), tbl = ptr_at(w + 0x10), fn = ptr_at(tbl + 0x478);
        api->log("settext: wrapper=%llx table=main+%llx fn=main+%llx", (unsigned long long)w,
                 (unsigned long long)(tbl - main_base), (unsigned long long)(fn - main_base));
    }
    if (verbose > 1)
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
    pl.d = 118 * pl.scale;
    pl.cx = -w / 2 + (w >= 1900 ? 300 : 210) * pl.scale + pl.d;
    pl.cy = h / 2 * 0.30f;
    pl.dmg_scale = 0.93f;
    pl.dmg_dy = -100;
    pl.name_y = 8;
    pl.head_y = 100;
    pl.arrow_s = 4.5f;
    pl.arrow_dy = 6;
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

static void panel_layout(Panel *p)
{
    tune_reload();
    Place pl = place_for(p);
    float s = pl.scale, ds = pl.dmg_scale * s;
    int toma = p->mode != MODE_AY;
    // attacker on the left (Damaged part), victim on the right (Hit part)
    // the part's own scale is animated by the game: the size goes on its N_All_00
    pane_xy(p->part[0], pl.cx - pl.d, pl.cy + pl.dmg_dy * s);
    // as the secondary half of a ¡TOMA! the Damaged part shows the panel's own racer with a smaller icon
    float dk = p->mode == MODE_TOMA ? 1.35f : 1.0f;
    pane_scale(p->dmg_all, pl.dmg_scale * dk, pl.dmg_scale * dk);
    pane_xy(p->part[1], pl.cx + pl.d, pl.cy);
    pane_scale(p->part[1], s, s);
    pane_show(p->part[1], 1);
    pane_xy(p->dmg_name, 0, pl.name_y);
    pane_scale(p->dmg_name, pl.name_s, pl.name_s);
    // one header, centred over the pair; the native burst stays behind the other racer's portrait (the victim of a
    // ¡TOMA!, the attacker of an ¡AY!), as in a battle
    pane_show(p->hit_msg, toma);
    pane_xy(p->hit_msg, -pl.d / s, pl.head_y);   // N_InOut_01 opens at scale 1
    pane_show(p->hit_base, toma);
    pane_show(p->dmg_msg, !toma);
    pane_xy(p->dmg_msg, pl.d / ds, (pl.head_y * 0.6f * s - pl.dmg_dy * s) / ds - 30);
    pane_scale(p->dmg_msg, 0.8f * s / ds, 0.8f * s / ds);
    pane_show(p->dmg_pict, !toma);
    if (verbose > 1) {   // research: effective scale chain of the attacker portrait
        static int n;
        if (++n % 120 == 0) {
            uint64_t icon = pane_find(p->part[0], "P_CharaIcon_00", 0);
            char line[900]; size_t len = 0;
            for (uint64_t q = icon; q && len + 80 < sizeof line; q = rd64(q + PANE_PARENT)) {
                len += (size_t)snprintf(line + len, sizeof line - len, " %.16s s=%.2f t=%.0f,%.0f", (const char *)mkw_guest_ptr(q + PANE_NAME),
                                        pane_f(q, PANE_S), pane_f(q, PANE_T), pane_f(q, PANE_T + 4));
                if (q == p->part[0]) break;
            }
            api->log("dmg chain:%s", line);
        }
    }
    // the arrow: the Hit part's video chat name label, holding an arrow glyph, between the two portraits
    if (p->arrow && p->arrow_set) {
        pane_show(p->vc, 1);
        pane_alpha(p->vc_id, 255);
        pane_show(p->vc_id, 1);
        for (int k = 0; k < 6; ++k) pane_show(p->vc_hide[k], 0);
        pane_show(p->arrow_win, 0);
        for (uint64_t q = p->arrow_text; q && q != p->vc; q = rd64(q + PANE_PARENT)) {   // N_Name_00 starts hidden
            pane_show(q, 1);
            if (rd8(q + PANE_ALPHA) == 0) pane_alpha(q, 255);
        }
        // Hit part > N_All_00 > N_LR_00 > N_InOut_01 (opens at 1) > L_VideoChat_00 at (0,-68) x0.65 > N_All_00 > N_ID_00
        pane_xy(p->arrow, -pl.d / (0.65f * s), (pl.arrow_dy + 68) / 0.65f);
        pane_scale(p->arrow, pl.arrow_s, pl.arrow_s);
    }
}

// The pending notice the game itself would set: Hit shows +0x278 and checks +0x280 against the panel's racer,
// Damaged shows +0x280 and checks +0x288.
static void set_pending(uint64_t ctrl, int toma, int32_t shown, int32_t checked)
{
    // Closed waits 30 frames before it opens again; both halves of the pair must open together
    uint64_t sm = ctrl + (toma ? 0x228 : 0x230);
    if (rd32(sm + 8) == 1 && rd32(sm + 12) < 30) wr32(sm + 12, 30);
    if (toma) {
        wr32(ctrl + HIT_VICTIM, shown);
        wr32(ctrl + HIT_ATTACKER, checked);
        atomic_thread_fence(memory_order_release);
        wr8(ctrl + HIT_PENDING, 1);
    } else {
        wr32(ctrl + DMG_ATTACKER, shown);
        wr32(ctrl + DMG_VICTIM, checked);
        atomic_thread_fence(memory_order_release);
        wr8(ctrl + DMG_PENDING, 1);
    }
}

static void notice_update(MkwCpu *c, int toma)
{
    uint64_t ctrl = c->x[0];
    uint64_t now = GetTickCount64();
    if (!readable(ctrl) || (ctrl & 7)) return;
    uint64_t part = ptr_at(ptr_at(ctrl + CTRL_LAYOUT) + LAYOUT_PART);
    if (!part || rd8(part + PART_ACTIVE) != 1) return;
    Panel *p = panel_for(c, ctrl, toma);
    if (!p->ready && p->ctrl[0] && p->ctrl[1]) panel_init(p);

    // 1. outside a battle the plugin is the source of the notices
    if (!in_battle(now) && hits.count != p->cursor[toma].seen) {
        int32_t me = player_racer(c, p->player);
        HnHit hit;
        lock();
        int got = hn_take(&hits, &p->cursor[toma], toma, me, now, &hit);
        unlock();
        if (got) {
            set_pending(ctrl, toma, toma ? hit.victim : hit.attacker, me);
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
        if (p->mode != (toma ? MODE_TOMA : MODE_AY) || p->shown[toma] != shown) {
            p->mode = toma ? MODE_TOMA : MODE_AY;
            p->shown[toma] = shown;
            p->secondary = !toma;
            p->secondary_racer = check;   // the panel's racer: attacker of a ¡TOMA!, victim of an ¡AY!
            if (verbose) api->log("pair: %s shows racer %d (panel racer %d)%s", toma ? "TOMA" : "AY", shown, check,
                                  in_battle(now) ? " from the battle" : "");
        }
    } else if (!pending && p->secondary == toma) {
        set_pending(ctrl, toma, p->secondary_racer, p->secondary_racer);
        p->shown[toma] = p->secondary_racer;
        p->secondary = -1;
    }
    // 3. the arrow glyph, once per HUD (a guest call)
    if (p->arrow && !p->arrow_set) {
        static const uint16_t glyph[] = {0x2192, 0};   // →
        uint64_t saved[8];
        memcpy(saved, c->x, sizeof saved);
        api->call(c, main_base + FN_SET_TEXT, 3, p->arrow_text, (uint64_t)0xffffffffu, (uint64_t)(uintptr_t)glyph);
        memcpy(c->x, saved, sizeof saved);
        p->arrow_set = 1;
    }
    // 4. one pair, one lifetime: the Damaged half stays open 60 frames, the Hit half 120. While both are open the
    //    Damaged timer follows the Hit one at half speed, so both halves close together.
    if (!toma) {
        uint64_t hit = p->ctrl[1];
        if (rd32(ctrl + 0x238) == 0 && rd32(hit + 0x230) == 0) wr32(ctrl + 0x23c, rd32(hit + 0x234) / 2);
    }
    // 5. the placement, every frame
    panel_layout(p);
}

static void toma_update(MkwCpu *c) { notice_update(c, 1); api->call_original(c); }
static void ay_update(MkwCpu *c) { notice_update(c, 0); api->call_original(c); }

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
    verbose = v ? atoi(v) : 0;
    const char *d = getenv("MKW_HIT_NOTIFICATIONS_DEMO");
    demo = d && *d == '1';
    const char *st = getenv("MKW_HIT_NOTIFICATIONS_STYLE");
    hybrid = !(st && !strcmp(st, "native"));
    api->on_game_loaded(loaded, NULL);
    return 0;
}
