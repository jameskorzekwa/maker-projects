#pragma once

#include <esp_wifi.h>
#include <esp_sleep.h>
#include <driver/gpio.h>

// Wi-Fi modem power save while the display is off. ESPHome applies its own
// (configured) mode again on every reconnect, which is fine: this is only
// an optimisation while idle.
static inline void knob_wifi_power_save(bool low) {
  esp_wifi_set_ps(low ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
}

// Rows of the knob's Settings list for the current fireplace state.
// Page ids: 4 Power, 5 Mode, 6 Fan, 7 Light, 8 Flame, 9 Brightness, 1 Back.
// Flame is listed only in Manual; in the other modes the IFC sets it.
static inline int settings_rows(int *rows, bool fireplace_on, int mode_sel) {
  int n = 0;
  rows[n++] = 1;   // Back first: a tap on Settings returns to Main
  rows[n++] = 4;
  rows[n++] = 5;
  rows[n++] = 6;
  rows[n++] = 7;
  if (mode_sel == 0) rows[n++] = 8;   // Manual: flame (stored while off)
  rows[n++] = 9;
  return n;
}

// State of charge (%) of a 1S LiPo from its voltage. The reading is first
// corrected to the open-circuit voltage with the cell + protection + lead
// resistance (about 0.2 ohm: 4.036 V at rest, 4.016 V at 88 mA, 4.000 V at
// 184 mA on the basement knob), so it holds under load and while charging.
// i_ma: + = into the cell.
static inline float knob_lipo_pct(float v_cell, float i_ma) {
  static const float V[] = {3.30f, 3.45f, 3.60f, 3.68f, 3.74f, 3.77f, 3.79f, 3.82f, 3.87f, 3.92f, 3.98f, 4.06f, 4.15f};
  static const float P[] = {0.0f,  3.0f,  7.0f,  10.0f, 20.0f, 30.0f, 40.0f, 50.0f, 60.0f, 70.0f, 80.0f, 90.0f, 100.0f};
  const int n = sizeof(V) / sizeof(V[0]);
  const float voc = v_cell - (i_ma / 1000.0f) * 0.20f;
  if (voc <= V[0]) return 0.0f;
  for (int k = 1; k < n; k++)
    if (voc <= V[k]) return P[k - 1] + (P[k] - P[k - 1]) * (voc - V[k - 1]) / (V[k] - V[k - 1]);
  return 100.0f;
}

// Input is ignored (and the "Connecting to Home Assistant" overlay shows) while
// the HA link is down: at once after a wake from idle sleep (await_ha), else
// once it has been down for after_ms. The loading screen has its own text.
static inline bool knob_ha_blocked(bool loading, bool connected, bool await_ha, uint32_t down_since_ms, uint32_t after_ms) {
  if (loading || connected) return false;
  return await_ha || (millis() - down_since_ms) >= after_ms;
}
