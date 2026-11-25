#include "hn_events.h"

#include <string.h>

static int valid_racer(int32_t r) { return r >= 0 && r < HN_MAX_RACERS; }

void hn_reset(HnState *s) { memset(s, 0, sizeof *s); }

void hn_cursor_reset(HnCursor *c, const HnState *s)
{
    c->seen = s->count;
    c->last_victim = c->last_attacker = -1;
    c->last_ms = 0;
}

static HnTrack *track_for(HnState *s, uint64_t key)
{
    for (int i = 0; i < s->ntracks; ++i)
        if (s->tracks[i].key == key) return &s->tracks[i];
    if (s->ntracks == HN_MAX_KARTS) s->ntracks = 0;   // a new race reallocated the karts: start over
    HnTrack *t = &s->tracks[s->ntracks++];
    t->key = key;
    t->type = -1;
    t->attacker = -1;
    return t;
}

int hn_observe(HnState *s, uint64_t key, int32_t victim, int32_t type, int32_t attacker, uint64_t now_ms)
{
    if (!key) return 0;
    HnTrack *t = track_for(s, key);
    int32_t old_type = t->type, old_attacker = t->attacker;
    t->type = type;
    t->attacker = attacker;
    if (type < 0 || !valid_racer(victim) || !valid_racer(attacker) || attacker == victim) return 0;
    if (old_type == type && old_attacker == attacker) return 0;   // the same reaction, still running
    return hn_push(s, victim, attacker, type, now_ms);
}

int hn_push(HnState *s, int32_t victim, int32_t attacker, int32_t type, uint64_t now_ms)
{
    if (!valid_racer(victim) || !valid_racer(attacker) || attacker == victim) return 0;
    HnHit *h = &s->ring[s->count % HN_RING];
    h->victim = victim;
    h->attacker = attacker;
    h->type = type;
    h->time_ms = now_ms;
    h->seq = ++s->count;
    return 1;
}

int hn_take(const HnState *s, HnCursor *c, int attacker_side, int32_t me, uint64_t now_ms, HnHit *out)
{
    uint32_t from = c->seen;
    if (s->count - from > HN_RING) from = s->count - HN_RING;
    c->seen = s->count;
    if (!valid_racer(me)) return 0;
    int found = 0;
    for (uint32_t n = s->count; n > from; --n) {
        const HnHit *h = &s->ring[(n - 1) % HN_RING];
        if (h->seq != n) continue;
        if (now_ms - h->time_ms > HN_MAX_AGE_MS) break;
        if ((attacker_side ? h->attacker : h->victim) != me) continue;
        if (attacker_side && h->type >= HN_TYPE_VICTIM_ONLY) continue;
        if (h->victim == c->last_victim && h->attacker == c->last_attacker && now_ms - c->last_ms < HN_REPEAT_MS)
            break;
        *out = *h;
        found = 1;
        break;
    }
    if (found) {
        c->last_victim = out->victim;
        c->last_attacker = out->attacker;
        c->last_ms = now_ms;
    }
    return found;
}
