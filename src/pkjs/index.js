'use strict';

// Phone side of Stochastic Fists: keeps the timeline in step with the watch.
// The watch hears when this script is ready, then sends its plan and
// reminder settings, and reports each finished workout.

var pins = require('./pins');

function insertPin(pin) {
  if (typeof Pebble.insertTimelinePin === 'function') {
    Pebble.insertTimelinePin(pin);
  } else {
    console.log('No local timeline pins here; skipped ' + pin.id);
  }
}

function deletePin(id) {
  if (typeof Pebble.deleteTimelinePin === 'function') {
    Pebble.deleteTimelinePin(id);
  }
}

Pebble.addEventListener('ready', function() {
  Pebble.sendAppMessage({ JsReady: 1 });
});

Pebble.addEventListener('appmessage', function(e) {
  var message = e.payload;
  var now = new Date();

  if (message.Rounds !== undefined) {
    var state = {
      reminderOn: !!message.ReminderOn,
      reminderMinute: message.ReminderMinute,
      rounds: message.Rounds,
      roundSecs: message.RoundSecs,
      restSecs: message.RestSecs,
      level: message.Level,
      trainedToday: !!message.TrainedToday
    };
    pins.stalePinIds(state, now).forEach(deletePin);
    pins.planPins(state, now).forEach(insertPin);
    console.log('Plan pins synced; reminder ' + (state.reminderOn ? 'on' : 'off'));
  }

  if (message.DoneRounds !== undefined) {
    var pin = pins.donePin({
      rounds: message.DoneRounds,
      totalRounds: message.DoneTotalRounds,
      punches: message.DonePunches,
      completed: !!message.DoneCompleted,
      avgBpm: message.DoneAvgBpm || 0,
      streak: message.Streak || 0
    }, now);
    insertPin(pin);
    console.log('Workout logged: ' + pin.layout.subtitle);
  }
});
