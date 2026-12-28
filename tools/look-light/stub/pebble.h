// Just enough of the Pebble SDK to run look_light.h on a computer.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct { int16_t x, y, z; bool did_vibrate; uint64_t timestamp; } AccelData;
typedef void (*AccelDataHandler)(AccelData *data, uint32_t num_samples);
typedef enum { ACCEL_SAMPLING_10HZ = 10 } AccelSamplingRate;
enum { HealthActivitySleep = 1, HealthActivityRestfulSleep = 2 };
#define PBL_HEALTH 1

extern AccelDataHandler fake_handler;
extern uint32_t fake_batch;
extern int fake_rate, fake_lights, fake_asleep;
extern bool fake_quiet, fake_stored, fake_stored_value;
extern AccelData fake_now;

static inline void accel_data_service_subscribe(uint32_t n, AccelDataHandler h) { fake_batch = n; fake_handler = h; fake_rate = 25; }
static inline void accel_data_service_unsubscribe(void) { fake_handler = NULL; }
static inline int accel_service_set_sampling_rate(AccelSamplingRate r) { fake_rate = r; return 0; }
static inline int accel_service_set_samples_per_update(uint32_t n) { fake_batch = n; return 0; }
static inline int accel_service_peek(AccelData *d) { *d = fake_now; return 0; }
static inline bool quiet_time_is_active(void) { return fake_quiet; }
static inline int health_service_peek_current_activities(void) { return fake_asleep; }
static inline void light_enable_interaction(void) { fake_lights++; }
static inline bool persist_exists(uint32_t k) { (void)k; return fake_stored; }
static inline bool persist_read_bool(uint32_t k) { (void)k; return fake_stored_value; }
static inline int persist_write_bool(uint32_t k, bool v) { (void)k; fake_stored = true; fake_stored_value = v; return 0; }
