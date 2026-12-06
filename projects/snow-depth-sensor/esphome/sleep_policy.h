#pragma once

#include <cmath>
#include <cstdint>

namespace snow {

// Primitive persisted fields only; zero reference means never sampled.
struct SleepMemory {
  float reference_inches{0};
  uint8_t hold_cycles{0};
};

struct SleepDecision {
  uint16_t minutes;
  const char *reason;
};

// Same scheduler used by the firmware and native tests. Distances are the
// unrounded filtered inches, never the rounded HA snow-depth helper.
class SleepPolicy {
 public:
  static constexpr float CHANGE_INCHES = 0.5f;
  static constexpr uint8_t HOLD_CYCLES = 4;

  static bool valid_distance(float inches) {
    return std::isfinite(inches) && inches > 300.0f / 25.4f &&
           inches < 5000.0f / 25.4f;
  }

  SleepMemory observe_distance(float inches, SleepMemory memory) {
    // At most one normal filtered sample per wake, including during OTA.
    if (sample_received_ || !valid_distance(inches)) return memory;
    sample_received_ = true;
    snow_present_ = baseline_inches_ - inches >= CHANGE_INCHES;
    const bool first = !valid_distance(memory.reference_inches);
    if (memory.hold_cycles > HOLD_CYCLES) memory.hold_cycles = HOLD_CYCLES;
    if (first) {
      memory.reference_inches = inches;
      memory.hold_cycles = snow_present_ ? HOLD_CYCLES : 0;
    } else if (snow_present_ &&
               memory.reference_inches - inches >= CHANGE_INCHES) {
      // Retain the reference between thresholds: two 0.25" changes count.
      memory.reference_inches = inches;
      memory.hold_cycles = HOLD_CYCLES;
    } else {
      if (memory.hold_cycles > 0) --memory.hold_cycles;
      // Melting raises the reference so subsequent new snow can be detected.
      if (inches > memory.reference_inches) memory.reference_inches = inches;
      if (!snow_present_) memory.hold_cycles = 0;
    }
    holding_ = memory.hold_cycles > 0;
    return memory;
  }

  void baseline(float inches) { baseline_inches_ = inches; }
  SleepMemory rebase(float inches) {
    sample_received_ = true;
    snow_present_ = baseline_inches_ - inches >= CHANGE_INCHES;
    holding_ = false;
    return {inches, 0};
  }

  void forecast_minutes(float minutes) {
    minutes_received_ = true;
    forecast_minutes_ = minutes;
  }
  void forecast_valid_until(float epoch_seconds) {
    expiry_received_ = true;
    valid_until_ = epoch_seconds;
  }
  bool valid_forecast(bool clock_valid, uint32_t now) const {
    return minutes_received_ && expiry_received_ && clock_valid &&
           std::isfinite(forecast_minutes_) && std::isfinite(valid_until_) &&
           (forecast_minutes_ == 30 || forecast_minutes_ == 60 ||
            forecast_minutes_ == 180 || forecast_minutes_ == 360) &&
           // HA numeric sensors use float: epoch seconds have 128-second
           // spacing today. Reserve a full ULP rather than accept an expiry
           // rounded into the future (also covers the 1-second send grace).
           static_cast<double>(valid_until_) > static_cast<double>(now) + 129.0 &&
           static_cast<double>(valid_until_) <= static_cast<double>(now) + 3600.0;
  }
  SleepDecision decide(bool clock_valid, uint32_t now) const {
    // A failed range never permits six-hour sleep or consumes the local hold,
    // but must not suppress a fresh forecast's shorter snowfall/risk interval.
    if (!sample_received_) {
      if (valid_forecast(clock_valid, now) && forecast_minutes_ <= 60)
        return {static_cast<uint16_t>(forecast_minutes_),
                "missing distance; forecast retry"};
      return {180, "missing distance"};
    }
    if (holding_) return {30, "local accumulation hold"};
    if (!valid_forecast(clock_valid, now)) return {180, "forecast unavailable"};
    const auto minutes = static_cast<uint16_t>(forecast_minutes_);
    if (minutes == 30) return {30, "current snow forecast"};
    if (minutes == 60) return {60, "forecast snow risk"};
    if (minutes == 180) return {180, "forecast fallback"};
    if (snow_present_) return {180, "stable existing snow"};
    return {360, "both forecasts clear"};
  }

 private:
  float baseline_inches_{36.0f};
  bool sample_received_{false};
  bool snow_present_{false};
  bool holding_{false};
  bool minutes_received_{false};
  bool expiry_received_{false};
  float forecast_minutes_{0};
  float valid_until_{0};
};

// ESPHome declares globals before custom includes: never use this custom type
// in an ESPHome global declaration.
inline SleepPolicy &sleep_policy() {
  static SleepPolicy instance;
  return instance;
}
}  // namespace snow
