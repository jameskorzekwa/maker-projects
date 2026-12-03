#pragma once
#include <cmath>
#include <cstdint>
#include <string>

namespace proflame_temperature {
// The basement sensor (Matter, battery) reports only when its reading moves by
// about 0.3 °C, which in a stable basement can take hours, and ESPHome receives
// a Home Assistant state only when it changes. So the reading counts while the
// HA subscription is up and HA reports the sensor available: HA sends
// "unavailable" (NAN here) when the Matter device drops off. Auto-off is the
// backstop for a reading that is available but wrong.
// Thermostat/Smart turn the fireplace off after this long without a change.
constexpr uint32_t AUTO_OFF_MS = 8u * 60u * 60u * 1000u;
inline float fahrenheit(float value, const std::string &unit) {
  if (!std::isfinite(value)) return NAN;
  float f = NAN;
  if (unit == "°F") f = value;
  if (unit == "°C") f = value * 9.0f / 5.0f + 32.0f;
  return std::isfinite(f) && f > 20.0f && f < 120.0f ? f : NAN;
}
inline float usable(float value, const std::string &unit, bool connected,
                    bool seen) {
  if (!connected || !seen) return NAN;
  return fahrenheit(value, unit);
}
// millis() wraps after ~49.7 days; unsigned subtraction keeps this correct.
inline bool auto_off_due(uint32_t now, uint32_t last_change) {
  return uint32_t(now - last_change) >= AUTO_OFF_MS;
}
}  // namespace proflame_temperature
