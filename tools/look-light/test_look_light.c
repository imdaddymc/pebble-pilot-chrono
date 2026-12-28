// Runs the faces' look_light.h against made-up wrist movements. This checks
// the logic only: whether the thresholds suit a real wrist needs a real watch.
#include <stdio.h>
#include <look_light.h>

AccelDataHandler fake_handler;
uint32_t fake_batch;
int fake_rate, fake_lights, fake_asleep;
bool fake_quiet, fake_stored, fake_stored_value;
AccelData fake_now;

static AccelData s_queue[25];
static uint32_t s_queued;
static int s_wakeups, s_failed;

static void feed(int x, int y, int z, int samples, bool vibrating) {
  for (int i = 0; i < samples; i++) {
    int n = (i % 2) ? 8 : -8;  // a little sensor noise
    fake_now = (AccelData){ .x = x + n, .y = y - n, .z = z + n, .did_vibrate = vibrating };
    if (!fake_handler) { s_queued = 0; continue; }
    s_queue[s_queued++] = fake_now;
    if (s_queued >= fake_batch) {
      uint32_t count = s_queued;
      s_queued = 0;
      s_wakeups++;
      fake_handler(s_queue, count);
    }
  }
}

static void typing(int samples) { feed(0, 300, -950, samples, false); }
static void reading(int samples) { feed(0, -300, -950, samples, false); }
static void hanging(int samples) { feed(-1000, 0, 50, samples, false); }
static void minutes(int n) { while (n--) { look_light_minute(); } }

static void check(const char *what, bool ok) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) { s_failed++; }
}

static int lights_during_look(void) {
  int before = fake_lights;
  typing(20);
  reading(20);
  return fake_lights - before;
}

int main(void) {
  look_light_init(false);
  check("off by default: no accelerometer stream", !fake_handler);
  check("off by default: a look does nothing", lights_during_look() == 0);

  look_light_set_enabled(true);
  check("switched on: 10 Hz stream, setting saved", fake_handler && fake_rate == 10 && fake_stored_value);
  check("typing, then reading: lights once", lights_during_look() == 1);
  int before = fake_lights;
  reading(300);
  check("still reading: no second light", fake_lights == before);
  hanging(20); reading(20);
  check("arm hanging, then reading: lights once", fake_lights == before + 1);
  before = fake_lights;
  hanging(300); typing(300); hanging(300);
  check("typing and hanging without a look: no light", fake_lights == before);
  feed(0, 300, -950, 20, true); feed(0, -300, -950, 20, true);
  check("vibrating samples are ignored", fake_lights == before);

  s_wakeups = 0;
  typing(400);
  check("at rest: 2.5 wake-ups a second", s_wakeups == 100);

  fake_quiet = true;
  before = fake_lights;
  typing(20); reading(20);
  check("Quiet Time: no light even before the next minute", fake_lights == before);
  minutes(1);
  check("Quiet Time: stream stops", !fake_handler);
  fake_quiet = false; minutes(1);
  check("Quiet Time over: stream resumes", fake_handler);

  fake_asleep = HealthActivitySleep; minutes(1);
  check("asleep: stream stops", !fake_handler);
  fake_asleep = 0; minutes(1);
  check("awake: stream resumes", fake_handler);

  look_light_set_low_battery(true);
  check("low battery: stream stops", !fake_handler);
  look_light_set_low_battery(false);
  check("battery back: stream resumes", fake_handler);

  for (int i = 0; i < LOOK_STILL_MINUTES - 1; i++) { feed(0, 0, -1000, 600, false); minutes(1); }
  check("still for 9 minutes: stream goes on", fake_handler);
  feed(0, 0, -1000, 600, false); minutes(2);
  check("still for 10 minutes: stream stops", !fake_handler);
  minutes(30);
  check("still lying there: stays stopped", !fake_handler);
  typing(1); minutes(1);
  check("moved: resumes at the next minute", fake_handler);
  check("and a look lights again", lights_during_look() == 1);
  for (int i = 0; i < LOOK_STILL_MINUTES + 1; i++) { feed(0, 0, -1000, 600, false); minutes(1); }
  check("still again: stream stops", !fake_handler);
  look_light_tap();
  check("wrist flick: resumes at once", fake_handler);

  look_light_set_enabled(false);
  check("switched off: stream stops, setting saved", !fake_handler && !fake_stored_value);
  minutes(1); look_light_tap();
  check("switched off: stays off", !fake_handler);

  look_light_set_enabled(true); look_light_deinit();
  check("face closes: stream stops", !fake_handler);

  printf(s_failed ? "%d FAILED\n" : "all passed\n", s_failed);
  return s_failed != 0;
}
