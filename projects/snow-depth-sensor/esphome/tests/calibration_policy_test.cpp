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
struct FakeNvs {
  CalibrationRecord durable{}, pending{};
  bool write_ok{true}, commit_ok{true}, read_ok{true}, corrupt_read{false};
  bool unrelated_preference_ok{false};
  int writes{0}, commits{0}, reads{0};
  bool write(const CalibrationRecord &r) {
    ++writes;
    pending = r;
    return write_ok;
  }
  bool commit() {
    ++commits;
    if (!commit_ok) return false;
    durable = pending;
    return true;
  }
  bool read(CalibrationRecord &r) {
    ++reads;
    r = durable;
    if (corrupt_read) ++r.at;
    return read_ok;
  }
};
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
  // Calibration succeeds independently of other ESPHome preference writes.
  FakeNvs nvs;
  assert(!nvs.unrelated_preference_ok);
  assert(persist_calibration(nvs, durable));
  assert(nvs.writes == 1 && nvs.commits == 1 && nvs.reads == 1);
  CalibrationPolicy nvs_reboot;
  assert(nvs_reboot.restore(nvs.durable));
  assert(nvs_reboot.record().id == durable.id);
  auto newer = durable;
  ++newer.id;
  newer.checksum = record_checksum(newer);
  nvs.commit_ok = false;
  assert(!persist_calibration(nvs, newer));
  assert(nvs.durable.id == durable.id);
  CalibrationPolicy commit_failed_reboot;
  assert(commit_failed_reboot.restore(nvs.durable));
  assert(commit_failed_reboot.record().id == durable.id);
  nvs.commit_ok = true;
  nvs.read_ok = false;
  assert(!persist_calibration(nvs, newer));
  // Committed but unverifiable is not acked. Reboot restores durable truth.
  CalibrationPolicy verify_failed_reboot;
  assert(verify_failed_reboot.restore(nvs.durable));
  assert(verify_failed_reboot.record().id == newer.id);
  nvs.read_ok = true;
  nvs.corrupt_read = true;
  assert(!persist_calibration(nvs, newer));
  nvs.corrupt_read = false;
  nvs.write_ok = false;
  const int commits_before = nvs.commits;
  assert(!persist_calibration(nvs, newer) && nvs.commits == commits_before);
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
  assert(!wake.should_sleep(40999, false));
  assert(wake.should_sleep(41000, false));
  assert(!wake.should_sleep(45000, true));
  wake.ota_begin();
  assert(!wake.should_sleep(45000, false));
  WakePolicy late;
  late.start(0);
  assert(!late.should_sleep(600000, true));
  late.calibration_begin(600000);
  assert(!late.should_sleep(600001, false)); // Releasing hold cannot interrupt.
  assert(!late.accept_distance(602999, 813));
  assert(late.accept_distance(603000, 813));
  assert(!late.should_sleep(611999, false));
  assert(late.should_sleep(612000, false));
  CalibrationPolicy late_calibration;
  assert(!late_calibration.accept(request(), true, NOW, 600000));
  assert(!late_calibration.timeout(true, NOW + 11, 611999));
  assert(late_calibration.timeout(true, NOW + 12, 612000));
  assert(!late_calibration.pending());
  assert(late_calibration.accept(request(), true, NOW + 12, 612001));
  WakePolicy late_success;
  late_success.start(0);
  late_success.calibration_begin(600000);
  late_success.distance_published(604000);
  late_success.calibration_end();
  assert(late_success.should_sleep(604000, false));
  WakePolicy rollover;
  rollover.start(0xffff0000U);
  rollover.calibration_begin(0xfffff000U);
  assert(!rollover.should_sleep(0x00001edfU, false));
  assert(rollover.should_sleep(0x00001ee0U, false));
}
