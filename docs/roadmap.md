# Stochastic Fists - Implementation Roadmap & Build Plan

A haptic-only Pebble watchapp that calls boxing combos via vibration so a fighter can shadowbox to music without looking at a screen. This plan is framed as PM sprints; each sprint ends in a runnable, demoable state on the `basalt` emulator.

## Sprint checklist

- [x] **Sprint 0 — Foundation:** Scaffold into repo root, set `targetPlatforms`, confirm default app builds + runs on `basalt`. Done = blank app launches on emulator.
- [x] **Sprint 1 — Haptic Dictionary & Combo Engine:** `combos.h/.c` with VibePatterns, `BoxingCombo` table, selector. Done = distinct haptics + combo data exist.
- [x] **Sprint 2a — Active Round UI:** Black round window (Bitham42 timer, Gothic28 combo), `window_load`/`window_unload` with proper layer creation/destruction.
- [x] **Sprint 2b — Timer Loop:** Three-timer engine (1s round, combo dispatcher, punch iterator), end-of-round warning in final 10s, countdown to `00:00`.
- [x] **Sprint 3a — Config Window:** `MenuLayer` (Rounds, Round Length, Rest Length, Start) pushing the round window; Config is the base window.
- [x] **Sprint 3b — Pause/Resume:** SELECT cancels timers, shows PAUSED overlay; SELECT again resumes.
- [x] **Sprint 4 — Rest Window + Round Cycling:** Inverted rest, `vibes_long_pulse()` on round end, round → rest → next round, return to Config after last round.
- [x] **Sprint 5 — Polish/Hardening/Release:** Color + round-screen layout, Quiet Time check, memory/leak audit, multi-platform build, settings persistence.

## v1.1 enhancements (post-review)

- **Distinct, more pronounced haptics:** six tuned patterns — jab `{180}`, cross `{330}`, hook `{140,90,140}`, uppercut `{90,70,90,70,240}`, slip `{520}`, roll `{240,110,240}` — plus a strong warning pulse. Each punch in a combo is scheduled after the previous pattern finishes playing (`vibe_pattern_total_ms` + gap) so rhythms stay crisp and never pile up.
- **Readable menu selection:** `menu_layer_set_normal_colors` / `menu_layer_set_highlight_colors` plus `menu_cell_layer_is_highlighted()` so the highlighted row is black-on-green (color) / white-on-black (B&W).
- **Workout length:** added a configurable **Rest Length** (30/60/90s) and a live **"Workout: M:SS"** header (exact total) computed from rounds, round length, and rest.
- **"Knockout Green" palette:** single green accent across the app (combo text, menu highlight, REST label); no red/yellow. Bright green on the dark round screen, deeper green on white, black/white fallback on B&W Pebbles.
- **Universal UI:** all layouts are computed from `layer_get_bounds` with `PBL_IF_RECT_ELSE` insets, verified on rectangular (basalt) and round (chalk) displays; colors via `PBL_IF_COLOR_ELSE`.
- **Bug fixes from review:** dynamic text now uses static buffers (`text_layer_set_text` does not copy); timer handles are nulled at callback entry; round and rest countdowns use separate `AppTimer` handles so an animated rest→round pop can't cancel the round timer; the SELECT press that opens the round window is swallowed so the round never starts paused.

## v2 — "Feel the numbers" redesign

- **Count-based haptics:** a punch is felt as its boxing number in quick taps (3 taps = 3, the lead hook), so lead and rear finally feel different and nothing has to be memorized. A slip is one long buzz, a roll two. Moves are separated by a gap ~3.5× the gap between taps. Constants live in `combos.h` (`TAP_ON_MS`, `TAP_OFF_MS`, `MOVE_GAP_MS`, `LONG_ON_MS`, `LONG_OFF_MS`) and still need tuning on a real wrist.
- **Call, then throw:** each combo is built into a single `VibePattern` (`combo_call_build`) and played as one "call", like a coach shouting it; the fighter throws after the call ends. The next call waits for throw time (`THROW_*_MS` in `workout_window.c`) and never overlaps the 10-second clapper or the bell (`session_can_call`).
- **Signals:** bell (1s buzz) starts and ends every round; the clapper (fast rattle) means 10 seconds left in a round or rest. Signals cancel any buzz in flight so they are always felt.
- **Dice identity:** six punch numbers, six die faces. The round screen draws the combo as dice that light up red while their taps play (defense tiles light gold, with one or two bars). Logo: a red glove whose knuckle pad is a die face (`assets/brand`).
- **Screens:** home "fight card" (logo, plan, button hints: Up guide, Select fight, Down settings) → workout (3-2-1, FIGHT!, rounds in the black/red corner, rests in the blue corner, progress track around the edge) → summary (KO!, rounds, time, combos, punches). Settings use a big-number picker; the guide plays every buzz on SELECT.
- **Safer controls:** BACK during a workout pauses instead of quitting; BACK again ends it (to the summary).
- **Settings:** round time 0:30–5:00 (30s steps), rest 0:15–2:00 (15s steps), rounds 1–12; v1 settings are migrated.
- **Architecture:** `session.c` is a pure state machine (countdown → round → rest → done) that the workout window ticks once a second and reacts to its events; windows are created on push and free themselves on unload.
- **Tests:** `test/run.sh` builds the pure logic (combos, settings, session) on the host with a stub `pebble.h` and runs it.

## v2.1 — training features

- **Difficulty levels:** Beginner (punches 1–4, combos of 2–3, slower pace), Fighter (default; v2 behavior), Pro (adds harder four-move combos with defense in the middle, faster pace). Each combo in `combos.c` is tagged with the easiest level that calls it; pacing is `combo_throw_time_ms`.
- **History and streaks:** `history.c` keeps the last seven days (a ring indexed by `day % 7`, one persisted blob) and the streak. A day counts once a workout finishes a round. The summary shows the streak from two days on; the History screen (settings menu, Progress) draws the week as bars.
- **Heart rate:** on watches with a sensor (`PBL_HEALTH` and the metric available), 1-second sampling during the workout, live BPM on the rest screen, average and peak on the summary. Sampling goes back to the default when the workout window closes.
- **Burnout finisher:** in the last round of a Fighter or Pro workout, the 10-second clapper starts a burnout: no more calls, nonstop punches until the bell (`session_in_burnout`).
- **Daily reminder:** off by default. When on, wakeups are scheduled for the next seven days at the chosen time, skipping today once trained. Every launch (including the reminder's own) schedules the week again, so it keeps going on its own. The reminder opens a "Time to train" screen: SELECT starts the workout, BACK closes the app, and it closes itself after a minute.
- **Timeline:** PebbleKit JS (`src/pkjs`) adds local pins with `Pebble.insertTimelinePin`: a plan pin for each of the next seven days at the reminder time, replaced by a log entry ("Trained · 3 rounds · 412 punches") when a workout finishes. Pins can only be created while the app's JS is running and can't carry actions, so the reminder itself uses wakeups.
- **Hardening:** reminder times are worked out for each date from its local noon, so they hold across daylight-saving changes, and a wakeup that clashes with another app's tries up to six minutes later. Messages to the phone wait until its script says it is ready and retry on failure, a finished workout first; only workouts that finish a round become log pins. Today's plan pin is left out once trained or once its time has passed.
- **The original Pebble (aplite):** 24KB for code and memory, so it leaves out the History screen and the timeline (`HAS_HISTORY_SCREEN`, `HAS_TIMELINE` in `theme.h`). Everything else is there.

## Environment (verified, ready)

- Pebble Tool v5.0.21, SDK 4.9.77 active (4.3 also installed); platforms `aplite/basalt/chalk/diorite/emery` present.
- Workspace is a git repo on `main`.
- Build/run loop: `pebble build` then `pebble install --emulator basalt`.

## Product decisions (resolving PRD ambiguities)

- "Stochastic" = weighted random selection over a *curated* combo table (real body mechanics), not random punches. `rand() % num_combos` picks among hand-authored `BoxingCombo`s.
- VibePattern `durations` = ON / OFF / ON (first segment vibrates). Matches the SDK.
- Rounds is a 1-by-1 counter (1-12, wraps 12 -> 1); Round Length (1:00/2:00/3:00) and Rest Length (30/60/90s) are time presets. All persist via `persist_*`. End-of-round warning fires in the final 10s.
- Primary target `basalt` (Pebble Time); also builds for `aplite/diorite/chalk/emery` (square + round, color + B&W, multiple sizes).

## Architecture

App flow across windows:

```mermaid
flowchart TD
  Config["Config Window (MenuLayer)"] -->|"SELECT Start"| Round["Active Round Window"]
  Round -->|"timer hits 00:00"| Rest["Rest Window (60s, inverted)"]
  Rest -->|"rest done, rounds left"| Round
  Rest -->|"last round done"| Config
  Round -->|"SELECT"| Paused["PAUSED overlay"]
  Paused -->|"SELECT"| Round
```

The core is three cooperating `AppTimer`s (no while/sleep loops; each repeating timer re-registers itself and we keep the handle for cancel):

```mermaid
flowchart LR
  RoundTimer["Round Timer 1000ms: countdown + UI + end-warning"]
  Dispatcher["Combo Dispatcher 3-5s: pick combo, index=0, show text"]
  PunchIter["Punch Iterator ~400ms: enqueue next VibePattern"]
  Dispatcher -->|"select combo"| PunchIter
  PunchIter -->|"more punches"| PunchIter
  PunchIter -->|"combo done"| Dispatcher
```

## File layout (created by scaffold, then implemented)

- `package.json` — project manifest: name, uuid, `targetPlatforms`, capabilities.
- `wscript` — auto-globs `src/c/**/*.c` (multi-file is fine).
- `src/c/stochastic_fists.c` — app lifecycle, the three windows, timer engine.
- `src/c/combos.h` / `src/c/combos.c` — haptic dictionary, `BoxingCombo` table, selector.

## Key code shapes

Haptic dictionary + combo data (`src/c/combos.c`, file-scope `const` so the durations stay valid):

```c
static const uint32_t PAT_JAB[]    = { 100 };
static const uint32_t PAT_HOOK[]   = { 100, 50, 100 };
static const uint32_t PAT_SLIP[]   = { 400 };
static const uint32_t PAT_WARN[]   = { 100,100,100,100,100,100,100 };

const VibePattern VP_JAB  = { .durations = PAT_JAB,  .num_segments = ARRAY_LENGTH(PAT_JAB)  };
const VibePattern VP_HOOK = { .durations = PAT_HOOK, .num_segments = ARRAY_LENGTH(PAT_HOOK) };
// ... VP_SLIP, VP_WARN

typedef struct { char *combo_text; const VibePattern **patterns; int num_punches; } BoxingCombo;

static const VibePattern *C_1_2[]     = { &VP_JAB, &VP_JAB };
static const VibePattern *C_1_2_3[]   = { &VP_JAB, &VP_JAB, &VP_HOOK };
static const VibePattern *C_SLIP_2[]  = { &VP_SLIP, &VP_JAB };
const BoxingCombo COMBOS[] = {
  { "1 - 2",      C_1_2,    2 },
  { "1 - 2 - 3",  C_1_2_3,  3 },
  { "Slip - 2",   C_SLIP_2, 2 },
  // ... ~8-12 curated combos
};
```

Timer callbacks (`src/c/stochastic_fists.c`):

```c
static void punch_timer_cb(void *data) {
  vibes_enqueue_custom_pattern(*s_combo->patterns[s_punch_index]);
  if (++s_punch_index < s_combo->num_punches)
    s_punch_timer = app_timer_register(400, punch_timer_cb, NULL);
  else
    s_combo_timer = app_timer_register(3000 + rand() % 2000, combo_timer_cb, NULL);
}
static void combo_timer_cb(void *data) {
  s_combo = &COMBOS[rand() % ARRAY_LENGTH(COMBOS)];
  s_punch_index = 0;
  text_layer_set_text(s_combo_layer, s_combo->combo_text);
  s_punch_timer = app_timer_register(0, punch_timer_cb, NULL);
}
```

Color/platform guard for combo text: `text_layer_set_text_color(s_combo_layer, PBL_IF_COLOR_ELSE(GColorYellow, GColorWhite));`

## Roadmap (sprints)

- **Sprint 0 — Foundation:** scaffold into repo root, set `targetPlatforms`, confirm default app builds + runs on `basalt`. Done = blank app launches on emulator.
- **Sprint 1 — Haptic Dictionary & Combo Engine:** `combos.h/.c` with VibePatterns, `BoxingCombo` table, selector; verify feel via a temporary button-triggered enqueue. Done = distinct haptics + combo data exist.
- **Sprint 2 — Active Round Window + Timer Loop:** black round window (Bitham42 timer, Gothic28 combo), three-timer engine, end-of-round warning, countdown to 00:00. Done = one round runs and calls combos haptically.
- **Sprint 3 — Config Window + Pause:** `MenuLayer` (Rounds 3/5/12, Length 2:00/3:00, Start) pushing the round window; SELECT pause/resume with PAUSED overlay. Done = configure → start → pause/resume.
- **Sprint 4 — Rest Window + Round Cycling:** inverted 60s rest, `vibes_long_pulse()` on round end, round → rest → next round, finish after last round. Done = full multi-round session.
- **Sprint 5 — Polish/Hardening/Release:** color + round-screen (`chalk`) layout, Quiet Time check (`quiet_time_is_active()`), memory/leak audit (`text_layer_destroy`/`window_destroy`, cancel all timers in unload/deinit), multi-platform build, optional settings persistence + app icon.

## Risks & senior-PM notes

- Quiet Time / Do Not Disturb suppresses vibrations — detect and warn the user.
- `vibes_enqueue_custom_pattern` queues; keep punch spacing (~400ms) >= longest pattern (250ms) to avoid pile-up.
- `AppTimer` handles are single-shot — re-register repeating timers and null handles after cancel to avoid use-after-free.
- Classic Pebble (`aplite`) has tight memory; keep combo text static and avoid heap churn.

## Backlog (post-MVP)

Difficulty/tempo levels, orthodox vs southpaw weighting, configurable rest length, settings persistence (`persist_*`), Clay companion config, Pebble 2 heart-rate gating, defensive-combo emphasis.
