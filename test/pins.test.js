// Tests for the phone-side timeline pins (src/pkjs/pins.js).
// Run by test/run.sh with TZ=UTC so local times are predictable.
'use strict';

var assert = require('assert');
var pins = require('../src/pkjs/pins');

var failures = 0;
var passed = 0;

function test(name, fn) {
  try {
    fn();
    passed++;
  } catch (e) {
    failures++;
    console.log('FAIL ' + name + ': ' + e.message);
  }
}

function copy(base, changes) {
  var result = {};
  Object.keys(base).forEach(function(k) { result[k] = base[k]; });
  Object.keys(changes).forEach(function(k) { result[k] = changes[k]; });
  return result;
}

var NOW = new Date(Date.UTC(2026, 11, 2, 15, 0));  // 2026-12-02 15:00
var PLAN = {
  reminderOn: true, reminderMinute: 18 * 60, rounds: 3, roundSecs: 180, restSecs: 60,
  level: 1, trainedToday: false,
};

test('a pin for each of the next 7 days at the reminder time', function() {
  var plan = pins.planPins(PLAN, NOW);
  assert.strictEqual(plan.length, 7);
  assert.strictEqual(plan[0].id, 'sf-20261202');
  assert.strictEqual(plan[0].time, '2026-12-02T18:00:00.000Z');
  assert.strictEqual(plan[1].id, 'sf-20261203');
  assert.strictEqual(plan[6].id, 'sf-20261208');
  assert.strictEqual(plan[6].time, '2026-12-08T18:00:00.000Z');
});

test('a plan pin shows the workout', function() {
  var layout = pins.planPins(PLAN, NOW)[0].layout;
  assert.strictEqual(layout.type, 'genericPin');
  assert.strictEqual(layout.title, 'Shadowbox');
  assert.strictEqual(layout.subtitle, '3 x 3:00 · Fighter');
  assert.strictEqual(layout.body, '3 rounds of 3:00 with 1:00 rests. 11:00 in all.');
  assert.strictEqual(layout.tinyIcon, 'system://images/TIMELINE_SPORTS');
});

test('a single round has no rests to mention', function() {
  var layout = pins.planPins(copy(PLAN, { rounds: 1, roundSecs: 120, level: 2 }), NOW)[0].layout;
  assert.strictEqual(layout.subtitle, '1 x 2:00 · Pro');
  assert.strictEqual(layout.body, '1 round of 2:00.');
});

test('today keeps its log pin once trained', function() {
  var plan = pins.planPins(copy(PLAN, { trainedToday: true }), NOW);
  assert.strictEqual(plan.length, 6);
  assert.strictEqual(plan[0].id, 'sf-20261203');
});

test('no plan pin for today once its time has passed', function() {
  var evening = new Date(Date.UTC(2026, 11, 2, 19, 0));
  var plan = pins.planPins(PLAN, evening);
  assert.strictEqual(plan.length, 6);
  assert.strictEqual(plan[0].id, 'sf-20261203');
  // Turning the reminder off still clears today's untrained pin.
  assert.strictEqual(pins.stalePinIds(copy(PLAN, { reminderOn: false }), evening)[0], 'sf-20261202');
});

test('the week runs on across the new year', function() {
  var plan = pins.planPins(PLAN, new Date(Date.UTC(2026, 11, 30, 9, 0)));
  assert.strictEqual(plan[0].id, 'sf-20261230');
  assert.strictEqual(plan[2].id, 'sf-20270101');
  assert.strictEqual(plan[2].time, '2027-01-01T18:00:00.000Z');
  assert.strictEqual(plan[6].id, 'sf-20270105');
});

test('no plan pins while the reminder is off', function() {
  assert.deepStrictEqual(pins.planPins(copy(PLAN, { reminderOn: false }), NOW), []);
});

test('turning the reminder off removes the coming plan pins', function() {
  var stale = pins.stalePinIds(copy(PLAN, { reminderOn: false }), NOW);
  assert.strictEqual(stale.length, 7);
  assert.strictEqual(stale[0], 'sf-20261202');
  assert.strictEqual(stale[6], 'sf-20261208');
  var trained = pins.stalePinIds(copy(PLAN, { reminderOn: false, trainedToday: true }), NOW);
  assert.strictEqual(trained[0], 'sf-20261203');  // today's log pin stays
  assert.deepStrictEqual(pins.stalePinIds(PLAN, NOW), []);
});

test('a finished workout turns the day into a log entry', function() {
  var done = pins.donePin({
    rounds: 3, totalRounds: 3, punches: 412, completed: true, avgBpm: 142, streak: 4,
  }, NOW);
  assert.strictEqual(done.id, 'sf-20261202');
  assert.strictEqual(done.time, NOW.toISOString());
  assert.strictEqual(done.layout.title, 'Trained');
  assert.strictEqual(done.layout.subtitle, '3 rounds · 412 punches');
  assert.strictEqual(done.layout.body, 'KO! Every round done. Average 142 BPM. 4-day streak.');
});

test('an early stop says how far it got', function() {
  var done = pins.donePin({
    rounds: 2, totalRounds: 3, punches: 150, completed: false, avgBpm: 0, streak: 1,
  }, NOW);
  assert.strictEqual(done.layout.subtitle, '2 of 3 rounds · 150 punches');
  assert.strictEqual(done.layout.body, 'Stopped early.');
});

console.log('pins: ' + passed + ' passed, ' + failures + ' failed');
process.exit(failures === 0 ? 0 : 1);
