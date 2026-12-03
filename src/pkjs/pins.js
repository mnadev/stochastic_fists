'use strict';

// Timeline pins for the daily workout. While the reminder is on, each of the
// next seven days gets a plan pin at the reminder time; a finished workout
// replaces its day's pin with a log entry, so the past timeline doubles as a
// training log. Pure functions of the watch's state, testable off the phone.

var LEVELS = ['Beginner', 'Fighter', 'Pro'];
var DAYS_AHEAD = 7;
var ICON = 'system://images/TIMELINE_SPORTS';
var DOT = ' · ';

function pad(n) {
  return (n < 10 ? '0' : '') + n;
}

function mmss(secs) {
  return Math.floor(secs / 60) + ':' + pad(secs % 60);
}

function count(n, one, many) {
  return n + ' ' + (n === 1 ? one : many);
}

// One pin per day, so a day's plan and its log entry share an id.
function dayId(date) {
  return 'sf-' + date.getFullYear() + pad(date.getMonth() + 1) + pad(date.getDate());
}

// `minute` minutes into the local day that is `offset` days from `now`.
function dayAt(now, offset, minute) {
  return new Date(now.getFullYear(), now.getMonth(), now.getDate() + offset,
                  Math.floor(minute / 60), minute % 60);
}

function daysFrom(first) {
  var days = [];
  for (var offset = first; offset < DAYS_AHEAD; offset++) {
    days.push(offset);
  }
  return days;
}

// Days from today that get a plan pin, matching the watch's reminders: today
// only while it is untrained and its time is still ahead. Once trained,
// today's pin is the log entry.
function planDays(state, now) {
  var todayPassed = dayAt(now, 0, state.reminderMinute) <= now;
  return daysFrom(state.trainedToday || todayPassed ? 1 : 0);
}

// Days whose plan pins go when the reminder is turned off: today's too,
// unless it is already the log entry.
function staleDays(state) {
  return daysFrom(state.trainedToday ? 1 : 0);
}

function planPins(state, now) {
  if (!state.reminderOn) {
    return [];
  }
  var total = state.rounds * state.roundSecs + (state.rounds - 1) * state.restSecs;
  var body = state.rounds === 1
    ? '1 round of ' + mmss(state.roundSecs) + '.'
    : state.rounds + ' rounds of ' + mmss(state.roundSecs) + ' with ' +
      mmss(state.restSecs) + ' rests. ' + mmss(total) + ' in all.';
  return planDays(state, now).map(function(offset) {
    var at = dayAt(now, offset, state.reminderMinute);
    return {
      id: dayId(at),
      time: at.toISOString(),
      layout: {
        type: 'genericPin',
        title: 'Shadowbox',
        subtitle: state.rounds + ' x ' + mmss(state.roundSecs) + DOT +
                  (LEVELS[state.level] || LEVELS[1]),
        body: body,
        tinyIcon: ICON
      }
    };
  });
}

// Plan pins to remove: the coming week's, once the reminder is turned off.
function stalePinIds(state, now) {
  if (state.reminderOn) {
    return [];
  }
  return staleDays(state).map(function(offset) {
    return dayId(dayAt(now, offset, 0));
  });
}

function donePin(result, now) {
  var rounds = result.completed
    ? count(result.rounds, 'round', 'rounds')
    : result.rounds + ' of ' + count(result.totalRounds, 'round', 'rounds');
  var body = [result.completed ? 'KO! Every round done.' : 'Stopped early.'];
  if (result.avgBpm > 0) {
    body.push('Average ' + result.avgBpm + ' BPM.');
  }
  if (result.streak > 1) {
    body.push(result.streak + '-day streak.');
  }
  return {
    id: dayId(now),
    time: now.toISOString(),
    layout: {
      type: 'genericPin',
      title: 'Trained',
      subtitle: rounds + DOT + count(result.punches, 'punch', 'punches'),
      body: body.join(' '),
      tinyIcon: ICON
    }
  };
}

module.exports = {
  dayId: dayId,
  planPins: planPins,
  stalePinIds: stalePinIds,
  donePin: donePin
};
