// Look to light: asks for the backlight when the wearer turns the watch to
// read it, without a flick. The detector is look.h, taken unchanged from
// https://github.com/JohnMetsn/look-to-light (MIT, see LOOK-LICENSE.txt); the
// sampling pace and the light call follow its look_watch.h. Added here: the
// setting, and stopping the accelerometer stream whenever it could not help.
//
// This file and look.h are the same in every face; tools/look-light tests them.
#pragma once
#include <pebble.h>
#include "look.h"

#define LOOK_LIGHT_KEY 20
#ifndef LOOK_LIGHT_DEFAULT
#define LOOK_LIGHT_DEFAULT false
#endif
// Off the wrist (or fast asleep): this many minutes without the watch turning
// by more than LOOK_STILL_MG stops the stream until it moves again.
#define LOOK_STILL_MINUTES 10
#define LOOK_STILL_MG 60

static bool s_look_enabled;
static bool s_look_low_battery;
static bool s_look_running;
static bool s_look_every;  // single samples are being delivered now
static uint8_t s_look_still_minutes;
static AccelData s_look_ref;

static bool prv_look_asleep(void) {
#if defined(PBL_HEALTH)
  return health_service_peek_current_activities() &
         (HealthActivitySleep | HealthActivityRestfulSleep);
#else
  return false;
#endif
}

static void prv_look_note_motion(const AccelData *d) {
  if (abs(d->x - s_look_ref.x) > LOOK_STILL_MG || abs(d->y - s_look_ref.y) > LOOK_STILL_MG ||
      abs(d->z - s_look_ref.z) > LOOK_STILL_MG) {
    s_look_ref = *d;
    s_look_still_minutes = 0;
  }
}

static void prv_look_accel_handler(AccelData *data, uint32_t num_samples) {
  for (uint32_t i = 0; i < num_samples; i++) {
    if (data[i].did_vibrate) { continue; }
    prv_look_note_motion(&data[i]);
    if (look_feed(data[i].x, data[i].y, data[i].z) == LOOK_STARTED &&
        !quiet_time_is_active() && !prv_look_asleep()) {
      // The system's normal short light: the wearer's backlight switch,
      // ambient light sensor and timeout all still apply.
      light_enable_interaction();
#if defined(LOOK_DEBUG)
      APP_LOG(APP_LOG_LEVEL_INFO, "LOOK light");
#endif
    }
  }
  // Reads every sample only while the arm may be rising to a look.
  if (look_near != s_look_every) {
    s_look_every = look_near;
    accel_service_set_samples_per_update(look_near ? 1 : LOOK_BATCH);
  }
}

static void prv_look_update(void) {
  bool want = s_look_enabled && !s_look_low_battery &&
              s_look_still_minutes < LOOK_STILL_MINUTES &&
              !quiet_time_is_active() && !prv_look_asleep();
  if (want == s_look_running) { return; }
  s_look_running = want;
#if defined(LOOK_DEBUG)
  APP_LOG(APP_LOG_LEVEL_INFO, "LOOK stream %s", want ? "on" : "off");
#endif
  if (want) {
    s_look_every = false;
    accel_data_service_subscribe(LOOK_BATCH, prv_look_accel_handler);
    accel_service_set_sampling_rate(ACCEL_SAMPLING_10HZ);
  } else {
    accel_data_service_unsubscribe();
  }
}

static void look_light_init(bool low_battery) {
  s_look_enabled = persist_exists(LOOK_LIGHT_KEY) ? persist_read_bool(LOOK_LIGHT_KEY)
                                                  : LOOK_LIGHT_DEFAULT;
  s_look_low_battery = low_battery;
  prv_look_update();
}

static void look_light_set_enabled(bool enabled) {
  if (enabled != s_look_enabled) {
    s_look_enabled = enabled;
    s_look_still_minutes = 0;
    persist_write_bool(LOOK_LIGHT_KEY, enabled);
  }
  prv_look_update();
}

static void look_light_set_low_battery(bool low_battery) {
  s_look_low_battery = low_battery;
  prv_look_update();
}

// Call once a minute.
static void look_light_minute(void) {
  if (!s_look_enabled) { return; }
  if (s_look_still_minutes < LOOK_STILL_MINUTES) {
    s_look_still_minutes++;  // any motion sets it back to 0
  } else {
    AccelData now;
    if (accel_service_peek(&now) == 0) { prv_look_note_motion(&now); }
  }
  prv_look_update();
}

// Call on a wrist flick, which also ends a pause for stillness.
static void look_light_tap(void) {
  s_look_still_minutes = 0;
  prv_look_update();
}

static void look_light_deinit(void) {
  if (s_look_running) { accel_data_service_unsubscribe(); }
}
