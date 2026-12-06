#include "../sleep_policy.h"
#include "../wake_policy.h"

#include <cassert>
#include <iostream>
#include <limits>

using snow::SleepMemory;
using snow::SleepPolicy;
constexpr uint32_t NOW = 1796300000;
constexpr float NAN_VALUE = std::numeric_limits<float>::quiet_NaN();

static void forecast(SleepPolicy &p, float minutes = 360) {
  p.forecast_minutes(minutes);
  p.forecast_valid_until(static_cast<float>(NOW + 2100));
}

// A new policy instance simulates every deep-sleep reboot; only the two
// primitive fields survive, exactly as in production restoring globals.
static int cycle(SleepMemory &memory, float inches, float minutes = 360) {
  SleepPolicy p;
  memory = p.observe_distance(inches, memory);
  forecast(p, minutes);
  return p.decide(true, NOW).minutes;
}

int main() {
  SleepMemory memory;
  assert(cycle(memory, 36) == 360);
  assert(cycle(memory, 35.75f) == 360);
  assert(memory.reference_inches == 36);  // Not the previous reading.
  assert(cycle(memory, 35.5f) == 30);
  assert(memory.hold_cycles == 4);
  assert(cycle(memory, 35.25f) == 30);
  assert(memory.reference_inches == 35.5f);
  assert(cycle(memory, 35) == 30);  // Cumulative 0.25 + 0.25 renews hold.
  assert(memory.hold_cycles == 4);
  for (int remaining : {3, 2, 1}) {
    assert(cycle(memory, 35) == 30);
    assert(memory.hold_cycles == remaining);
  }
  assert(cycle(memory, 35) == 180);  // Four 30-minute sleeps completed.
  assert(memory.hold_cycles == 0);
  assert(cycle(memory, 35, 60) == 60);
  assert(cycle(memory, 35, 30) == 30);
  assert(cycle(memory, 35) == 180);  // Old stable snow is not accumulation.
  assert(cycle(memory, 35.25f) == 180);  // Melt raises reference.
  assert(memory.reference_inches == 35.25f);
  assert(cycle(memory, 34.75f) == 30);  // New snow after partial melt.
  assert(cycle(memory, 36) == 360);
  assert(memory.hold_cycles == 0);

  memory = {};
  assert(cycle(memory, 32.2047f) == 30);  // First post-upgrade observation.
  assert(memory.hold_cycles == 4);
  const auto retained = memory;
  for (float invalid : {NAN_VALUE, std::numeric_limits<float>::infinity(),
                        -1.0f, 0.0f, 300.0f / 25.4f, 5000.0f / 25.4f}) {
    assert(cycle(memory, invalid, 30) == 30);
    assert(memory.reference_inches == retained.reference_inches);
    assert(memory.hold_cycles == retained.hold_cycles);
  }
  // Failed acquisition respects only a valid, shorter forecast; it never
  // converts a clear forecast into six-hour sleep or consumes local memory.
  for (float minutes : {30.0f, 60.0f, 180.0f, 360.0f}) {
    SleepPolicy missing;
    forecast(missing, minutes);
    assert(missing.decide(true, NOW).minutes ==
           (minutes <= 60 ? minutes : 180));
    assert(missing.decide(false, NOW).minutes == 180);
    missing.forecast_valid_until(NOW - 200);
    assert(missing.decide(true, NOW).minutes == 180);
  }
  for (float invalid : {0.0f, -30.0f, 15.0f, 59.9f, NAN_VALUE,
                        std::numeric_limits<float>::infinity()}) {
    SleepPolicy missing;
    forecast(missing, invalid);
    assert(missing.decide(true, NOW).minutes == 180);
  }
  SleepPolicy missing_forecast;
  assert(missing_forecast.decide(true, NOW).minutes == 180);
  missing_forecast.forecast_minutes(30);
  assert(missing_forecast.decide(true, NOW).minutes == 180);
  SleepPolicy missing_minutes;
  missing_minutes.forecast_valid_until(NOW + 2100);
  assert(missing_minutes.decide(true, NOW).minutes == 180);
  SleepPolicy once;
  memory = once.observe_distance(32.2047f, memory);
  auto repeated = once.observe_distance(32.2047f, memory);
  assert(repeated.hold_cycles == memory.hold_cycles);

  SleepPolicy p;
  p.observe_distance(36, {});
  assert(p.decide(true, NOW).minutes == 180);
  p.forecast_minutes(360);
  assert(p.decide(true, NOW).minutes == 180);  // Missing attribute this boot.
  p.forecast_valid_until(NOW + 2100);
  assert(p.decide(false, NOW).minutes == 180);  // No synchronized HA clock.
  assert(p.decide(true, NOW).minutes == 360);
  for (float minutes : {30.0f, 60.0f, 180.0f, 360.0f}) {
    p.forecast_minutes(minutes);
    assert(p.decide(true, NOW).minutes == minutes);
  }
  for (float minutes : {0.0f, -30.0f, 15.0f, 59.9f, 361.0f, NAN_VALUE,
                        std::numeric_limits<float>::infinity()}) {
    p.forecast_minutes(minutes);
    assert(p.decide(true, NOW).minutes == 180);
  }
  p.forecast_minutes(360);
  for (float expiry : {0.0f, static_cast<float>(NOW - 200),
                       static_cast<float>(NOW), static_cast<float>(NOW + 1),
                       static_cast<float>(NOW + 4000),
                       NAN_VALUE, std::numeric_limits<float>::infinity()}) {
    p.forecast_valid_until(expiry);
    assert(p.decide(true, NOW).minutes == 180);
  }
  // Exact float-representable epoch tests around conservative TTL bounds.
  constexpr uint32_t EPOCH = 1796300032;
  static_assert(static_cast<uint32_t>(static_cast<float>(EPOCH)) == EPOCH,
                "test epoch must be representable");
  p.forecast_valid_until(static_cast<float>(EPOCH + 128));
  assert(p.decide(true, EPOCH).minutes == 180);
  p.forecast_valid_until(static_cast<float>(EPOCH + 256));
  assert(p.decide(true, EPOCH).minutes == 360);
  assert(p.decide(true, EPOCH + 127).minutes == 180);
  p.forecast_valid_until(static_cast<float>(EPOCH + 3584));
  assert(p.decide(true, EPOCH).minutes == 360);
  p.forecast_valid_until(static_cast<float>(EPOCH + 3712));
  assert(p.decide(true, EPOCH).minutes == 180);
  SleepPolicy attribute_only;
  attribute_only.observe_distance(36, {});
  attribute_only.forecast_valid_until(NOW + 2100);
  assert(attribute_only.decide(true, NOW).minutes == 180);
  SleepPolicy reboot;
  reboot.observe_distance(36, {});
  assert(reboot.decide(true, NOW).minutes == 180);
  SleepPolicy offline_snow;
  offline_snow.observe_distance(32.2047f, {});
  assert(offline_snow.decide(false, 0).minutes == 30);  // Local evidence wins.

  // The same production WakePolicy guards entry again after the 1s grace.
  snow::WakePolicy wake;
  wake.start(0);
  assert(wake.should_sleep(30000, false));
  assert(wake.should_sleep(31000, false));  // Failed wake remains bounded.
  wake.ota_begin();
  assert(!wake.should_sleep(31000, false));
  wake.ota_finished(31000);
  assert(!wake.should_sleep(32000, false));  // Recovery wins after delay too.
  assert(wake.should_sleep(36000, false));
  assert(!wake.should_sleep(37000, true));  // Maintenance during grace wins.
  std::cout << "adaptive sleep policy regressions passed\n";
}
