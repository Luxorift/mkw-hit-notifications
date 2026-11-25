#include "hn_events.h"

#include <stdio.h>

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void test_new_hit_once(void)
{
    HnState s; hn_reset(&s);
    CHECK(hn_observe(&s, 0x1000, 5, -1, -1, 0) == 0);
    CHECK(hn_observe(&s, 0x1000, 5, 1, 3, 10) == 1);      // spin by racer 3
    CHECK(hn_observe(&s, 0x1000, 5, 1, 3, 26) == 0);      // same reaction next frame
    CHECK(hn_observe(&s, 0x1000, 5, -1, 3, 900) == 0);    // reaction over (attacker field keeps its value)
    CHECK(hn_observe(&s, 0x1000, 5, 1, 3, 1200) == 1);    // hit again by the same racer
    CHECK(s.count == 2);
}

static void test_no_attacker_no_hit(void)
{
    HnState s; hn_reset(&s);
    CHECK(hn_observe(&s, 0x2000, 4, 1, -1, 0) == 0);      // wall, hazard, own item without owner
    CHECK(hn_observe(&s, 0x2000, 4, 3, 4, 0) == 0);       // own bomb: attacker == victim
    CHECK(hn_observe(&s, 0x2000, 4, 8, 40, 0) == 0);      // out of range
    CHECK(s.count == 0);
}

static void test_attacker_change_during_reaction(void)
{
    HnState s; hn_reset(&s);
    hn_observe(&s, 0x3000, 2, -1, -1, 0);
    CHECK(hn_observe(&s, 0x3000, 2, 1, 8, 0) == 1);
    CHECK(hn_observe(&s, 0x3000, 2, 3, 7, 100) == 1);     // hit by another racer before recovering
}

static void test_take_sides(void)
{
    HnState s; hn_reset(&s);
    HnCursor toma, ay; hn_cursor_reset(&toma, &s); hn_cursor_reset(&ay, &s);
    hn_observe(&s, 0x10, 7, 1, 0, 100);   // I (0) hit racer 7
    hn_observe(&s, 0x20, 0, 3, 9, 100);   // racer 9 hit me
    hn_observe(&s, 0x30, 4, 1, 5, 100);   // others: never mine
    HnHit h;
    CHECK(hn_take(&s, &toma, 1, 0, 120, &h) == 1 && h.victim == 7 && h.attacker == 0);
    CHECK(hn_take(&s, &ay, 0, 0, 120, &h) == 1 && h.victim == 0 && h.attacker == 9);
    CHECK(hn_take(&s, &toma, 1, 0, 140, &h) == 0);        // consumed
    CHECK(hn_take(&s, &ay, 0, 0, 140, &h) == 0);
}

static void test_newest_only_and_age(void)
{
    HnState s; hn_reset(&s);
    HnCursor c; hn_cursor_reset(&c, &s);
    hn_observe(&s, 0x10, 3, 1, 0, 100);
    hn_observe(&s, 0x20, 4, 1, 0, 110);
    HnHit h;
    CHECK(hn_take(&s, &c, 1, 0, 120, &h) == 1 && h.victim == 4);   // the newest of two
    CHECK(hn_take(&s, &c, 1, 0, 130, &h) == 0);                    // the older one is not queued behind it
    hn_observe(&s, 0x30, 6, 1, 0, 200);
    CHECK(hn_take(&s, &c, 1, 0, 200 + HN_MAX_AGE_MS + 1, &h) == 0); // too old (game paused, menu)
}

static void test_repeat_pair_suppressed(void)
{
    HnState s; hn_reset(&s);
    HnCursor c; hn_cursor_reset(&c, &s);
    HnHit h;
    hn_observe(&s, 0x10, 3, 1, 0, 100);
    CHECK(hn_take(&s, &c, 1, 0, 100, &h) == 1);
    hn_observe(&s, 0x10, 3, 3, 0, 300);                             // same pair, another reaction type
    CHECK(hn_take(&s, &c, 1, 0, 300, &h) == 0);
    hn_observe(&s, 0x10, 3, -1, 0, 1000);
    hn_observe(&s, 0x10, 3, 1, 0, 1100);
    CHECK(hn_take(&s, &c, 1, 0, 1100, &h) == 1);                    // later: shown again
}

static void test_split_screen_cursors(void)
{
    HnState s; hn_reset(&s);
    HnCursor p1, p2; hn_cursor_reset(&p1, &s); hn_cursor_reset(&p2, &s);
    hn_observe(&s, 0x10, 1, 1, 0, 100);   // player 1 (racer 0) hits player 2 (racer 1)
    HnHit h;
    CHECK(hn_take(&s, &p1, 1, 0, 110, &h) == 1);   // ¡TOMA! for player 1
    CHECK(hn_take(&s, &p2, 1, 1, 110, &h) == 0);   // not a ¡TOMA! for player 2
    HnCursor p2ay; hn_cursor_reset(&p2ay, &s);
    p2ay.seen = 0;
    CHECK(hn_take(&s, &p2ay, 0, 1, 110, &h) == 1 && h.attacker == 0);   // ¡AY! for player 2
}

static void test_track_table_wraps(void)
{
    HnState s; hn_reset(&s);
    for (uint64_t k = 1; k <= HN_MAX_KARTS + 5; ++k) hn_observe(&s, k * 0x100, 1, -1, -1, 0);
    CHECK(s.ntracks <= HN_MAX_KARTS);
    CHECK(hn_observe(&s, 0x999900, 1, 1, 2, 0) == 1);
}

static void test_victim_only(void)
{
    HnState s; hn_reset(&s);
    HnCursor toma, ay; hn_cursor_reset(&toma, &s); hn_cursor_reset(&ay, &s);
    hn_push(&s, 0, 5, HN_TYPE_VICTIM_ONLY + 25, 100);   // racer 5 inked me
    hn_push(&s, 7, 0, HN_TYPE_VICTIM_ONLY + 25, 100);   // I inked racer 7
    HnHit h;
    CHECK(hn_take(&s, &ay, 0, 0, 110, &h) == 1 && h.attacker == 5);
    CHECK(hn_take(&s, &toma, 1, 0, 110, &h) == 0);       // no ¡TOMA! for ink
}

int main(void)
{
    test_victim_only();
    test_new_hit_once();
    test_no_attacker_no_hit();
    test_attacker_change_during_reaction();
    test_take_sides();
    test_newest_only_and_age();
    test_repeat_pair_suppressed();
    test_split_screen_cursors();
    test_track_table_wraps();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("hn_events: all tests passed\n");
    return 0;
}
