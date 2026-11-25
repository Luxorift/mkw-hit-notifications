// Hit Notifications Everywhere: hit detection and delivery rules, free of any game access (unit tested).
//
// The plugin watches every kart's reaction state once per kart update. A reaction that starts (or changes to another
// attacker) with an identifiable attacker is a hit: victim = the kart, attacker = the racer the game recorded. Each
// native notice control (one "¡TOMA!" and one "¡AY!" per local player's HUD panel) then takes the newest hit that
// concerns its own racer.
#ifndef HN_EVENTS_H
#define HN_EVENTS_H

#include <stdint.h>

#define HN_MAX_RACERS 32      // racer indices the plugin accepts (the game has up to 24)
#define HN_MAX_KARTS 64       // reaction components tracked at once
#define HN_RING 64            // hits kept for the notice controls
#define HN_MAX_AGE_MS 1500    // a hit older than this is never shown
#define HN_REPEAT_MS 700      // the same victim/attacker pair is not shown twice within this time
#define HN_TYPE_VICTIM_ONLY 1000   // hits of this type and above show only the victim's "¡AY!" (Blooper ink)

typedef struct {
    int32_t victim, attacker, type;
    uint64_t time_ms;
    uint32_t seq;            // 1 + position in the ring's history; 0 = empty slot
} HnHit;

typedef struct {
    uint64_t key;            // the reaction component's address
    int32_t type, attacker;  // as last seen
} HnTrack;

typedef struct {
    HnTrack tracks[HN_MAX_KARTS];
    int ntracks;
    HnHit ring[HN_RING];
    uint32_t count;          // hits recorded so far
} HnState;

typedef struct {
    uint32_t seen;           // hits up to this count were looked at
    int32_t last_victim, last_attacker;
    uint64_t last_ms;
} HnCursor;

void hn_reset(HnState *s);
void hn_cursor_reset(HnCursor *c, const HnState *s);

// Records a hit directly (development demo, item effects found elsewhere). Returns 1 when valid.
int hn_push(HnState *s, int32_t victim, int32_t attacker, int32_t type, uint64_t now_ms);

// One kart's reaction state after its update. Returns 1 when it records a new hit.
int hn_observe(HnState *s, uint64_t key, int32_t victim, int32_t type, int32_t attacker, uint64_t now_ms);

// The newest unseen hit for a notice control: attacker_side 1 = "¡TOMA!" (me hit someone), 0 = "¡AY!" (someone hit
// me). Older matching hits are skipped (one notice at a time, as the game does). Returns 1 and fills out.
int hn_take(const HnState *s, HnCursor *c, int attacker_side, int32_t me, uint64_t now_ms, HnHit *out);

#endif
