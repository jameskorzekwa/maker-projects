#define SNOW_NATIVE_TEST
#include "../calibration_policy.h"
#include "../sleep_policy.h"
#include "../wake_policy.h"
#include <cassert>
#include <limits>

using namespace snow;
static constexpr uint32_t NOW = 1796320000;
static CalibrationRequest request(uint64_t id = 1, float depth = 6.5f) {
  return {id, NOW, NOW + 28800, depth};
}
static float sample(CalibrationPolicy &p) {
  float distance = 0;
  for (int mm : {813, 814, 812, 900}) assert(!p.frame(mm, distance));
  assert(p.frame(813, distance));
  return distance;
}
int main() {
  uint64_t id;
  assert(decimal_id("18446744073709551615", id) && id == UINT64_MAX);
  for (auto s : {"", "0", "-1", "1e3", "1.0", "18446744073709551616"})
    assert(!decimal_id(s, id));
  CalibrationPolicy p;
  assert(p.baseline() == 36);
  sample(p); // Old boot sample is deliberately discarded on acceptance.
  assert(!p.accept(request(), true, NOW, 100));
  bool saved = false;
  auto save = [&](const CalibrationRecord &) { saved = true; return true; };
  assert(p.apply(32, true, NOW, 101, save) && !saved);
  float raw = sample(p);
  assert(std::strcmp(p.accept(request(), true, NOW, 200), "pending") == 0);
  assert(p.apply(raw + 1, true, NOW, 4100, save) && !saved);
  CalibrationRecord durable;
  assert(!p.apply(raw, true, NOW, 4100, [&](const CalibrationRecord &r) {
    durable = r; return true;
  }));
  assert(std::fabs(p.baseline() - (raw + 6.5f)) < 0.001f);
  assert(p.snow_depth(raw) == 6.5f);
  assert(std::strcmp(p.accept(request(), false, NOW + 40000, 5000), "replay") == 0);
  assert(p.accept(request(2), true, NOW, 5000)); // Same-boot replacement guard.
  CalibrationPolicy reboot;
  assert(reboot.restore(durable));
  assert(reboot.baseline() == p.baseline());
  assert(std::strcmp(reboot.accept(request(), true, NOW, 0), "replay") == 0);
  assert(!reboot.accept(request(2, 0), true, NOW, 0));
  raw = sample(reboot);
  assert(!reboot.apply(raw, true, NOW, 4000, save));
  assert(reboot.baseline() == raw && reboot.snow_depth(raw) == 0);
  assert(reboot.snow_depth(raw + 1) == 0);

  for (float depth : {-1.f, 121.f, INFINITY, NAN}) {
    CalibrationPolicy invalid;
    assert(invalid.accept(request(3, depth), true, NOW, 0));
    assert(!invalid.pending());
  }
  CalibrationPolicy invalid;
  assert(invalid.accept(request(), false, NOW, 0));
  assert(invalid.accept(request(), true, NOW - 1, 0));
  assert(invalid.accept(request(), true, NOW + 28800, 0));
  auto reversed = request(); reversed.expires = NOW - 1;
  assert(invalid.accept(reversed, true, NOW, 0));
  CalibrationPolicy expiry;
  assert(!expiry.accept(request(), true, NOW + 28799, 0));
  raw = sample(expiry);
  saved = false;
  assert(expiry.apply(raw, true, NOW + 28800, 4000, save) && !saved);
  CalibrationPolicy deadline;
  assert(!deadline.accept(request(), true, NOW, 0));
  assert(deadline.timeout(true, NOW, 12000) && !deadline.pending());
  CalibrationPolicy failed;
  assert(failed.restore(durable));
  assert(!failed.accept(request(2), true, NOW, 0));
  raw = sample(failed);
  assert(failed.apply(raw, true, NOW, 4000, [](const CalibrationRecord &) { return false; }));
  assert(failed.record().id == 1 && failed.baseline() == durable.baseline);
  CalibrationPolicy failed_reboot;
  assert(failed_reboot.restore(durable));
  assert(!failed_reboot.accept(request(2), true, NOW, 0));
  for (int corruption = 0; corruption < 5; ++corruption) {
    auto bad = durable;
    if (corruption == 0) bad.baseline += 1; // Torn/mismatched contents.
    if (corruption == 1) { bad.version = 2; bad.checksum = record_checksum(bad); }
    if (corruption == 2) { bad.baseline = NAN; bad.checksum = record_checksum(bad); }
    if (corruption == 3) { bad.distance = INFINITY; bad.checksum = record_checksum(bad); }
    if (corruption == 4) { bad.baseline = 300; bad.checksum = record_checksum(bad); }
    CalibrationPolicy restored;
    assert(!restored.restore(bad));
  }
  CalibrationPolicy excessive;
  assert(!excessive.accept(request(4, 120), true, NOW, 0));
  for (int i = 0; i < 5; ++i) excessive.frame(4000, raw);
  saved = false;
  assert(excessive.apply(raw, true, NOW, 4000, save) && !saved);
  SleepPolicy scheduler;
  scheduler.baseline(38.5);
  auto memory = scheduler.observe_distance(32, {33, 0});
  assert(memory.hold_cycles == 4);
  memory = scheduler.rebase(32);
  assert(memory.reference_inches == 32 && memory.hold_cycles == 0);
  memory = scheduler.observe_distance(31, memory); // Same-boot guard survives rebase.
  assert(memory.reference_inches == 32 && memory.hold_cycles == 0);
  scheduler.forecast_minutes(360);
  scheduler.forecast_valid_until(NOW + 3000);
  assert(scheduler.decide(true, NOW).minutes == 180); // Corrected baseline sees snow.
  WakePolicy wake;
  wake.start(0);
  wake.distance_published(4000);
  wake.battery_published(4000, true);
  wake.observe_connection(4000, true);
  wake.calibration_begin(29000);
  assert(!wake.accept_distance(31000, 813));
  assert(wake.accept_distance(32000, 813));
  assert(!wake.should_sleep(44000, false));
  assert(wake.should_sleep(45000, false));
  assert(!wake.should_sleep(45000, true));
  wake.ota_begin();
  assert(!wake.should_sleep(45000, false));
}
