#include <pebble.h>
#include "home_window.h"
#include "settings.h"

// Stochastic Fists: a shadowboxing caller you feel instead of read. Combos are
// tapped out in boxing numbers (three taps = 3, the lead hook) so a fighter
// can train to music without looking at the watch.

static WorkoutSettings s_settings;

int main(void) {
  srand(time(NULL));
  settings_load(&s_settings);
  home_window_push(&s_settings);
  app_event_loop();
  window_stack_pop_all(false);  // each window frees itself on unload
}
