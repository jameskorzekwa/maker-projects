# Fireplace Knob

A round 2.1-inch rotary display that controls a gas fireplace through Home
Assistant. It runs ESPHome with an LVGL interface and works with the knob
alone, with no touch input.

## Screens

```
SLEEP --tap--> MAIN --tap--> SETTINGS (icon arc) --tap on icon--> EDIT (Power/Mode/Fan/Light/Flame/Brightness)
  |             |  ^            |  ^                        |
  | turn        |  | tap/10 s   |  +---------- tap ---------+
  v             |  |            +-- "Back" + tap --> MAIN
SET POINT <--turn+  |
  +-----------------+
Any screen: 10 s with no input --> SLEEP.
Hold anywhere: "Turning ON in 2... 1" while held, fireplace on/off at 0; release earlier = abort.
CrowPanel: SLEEP + fireplace off for 30 s --> DISPLAY OFF (backlight off, Wi-Fi modem sleep).
Dial on battery: 30 s idle --> light sleep (dark, instant wake on tap/turn/USB) --> 10 min --> power off.
```

The full state machines (screens, button, HA data, sleep/power, battery) and
the rules that keep them working are in [`behavior.md`](behavior.md).

| Screen | Shows | Turn | Tap |
| --- | --- | --- | --- |
| **Sleep** | Room temperature at the Sleep brightness with the set point ("Set 68°", or "Flame 3" in Manual) underneath, a big flame / crossed flame for on / off, and the battery icon with its percentage (knobs with a battery). CrowPanel: after 30 s with the fireplace off the backlight turns fully off (Display Off) until touched or the fireplace turns on | Opens Set Point showing the current value; the value only changes once the knob has paused 0.5 s (a fast spin from Sleep/Main changes nothing) | Main |
| **Main** | Room temperature, set point (or flame height in Manual), mode, fan and light state | Set Point | Settings |
| **Set Point** | Set temperature (Manual: flame height, stored while off). No status row; Main shows the state | ±1 °F (or ±1 flame) | Main (10 s idle goes to Sleep) |
| **Settings** | An arc of icons across the top (Back, Power, Mode, Fan, Light, Flame, Brightness) with a live preview of the highlighted setting underneath. Back is highlighted on entry. Flame appears only in Manual while burning | Move the highlight along the arc | Edit that setting (the arc dims); Back → Main |
| **Power** | ON/OFF | Choose | Apply and return to Settings |
| **Mode** | Manual / Thermostat / Smart | Choose | Apply and return to Settings. While off, only picks the mode for the next turn-on |
| **Fan / Light / Flame** | Fan 0–6, light on/off, flame 1–6 | Change (sent ~1 s after you stop) | Back to the Settings arc, same icon highlighted |
| **Brightness** | Awake brightness, then Sleep brightness (previewed live) | ±5 % | Next step, then Settings |

- Only a long press, or Power in Settings, ever lights the fireplace. Set
  Point while the fireplace is off just stores the value ("Saved for next
  turn-on"); Flame is locked while off.
- Power and Mode changes are discarded if the screen times out before you tap.
- The Proflame 2 IFC handles the fan delays itself: the blower starts about
  5 minutes after the burner lights and runs about 12 minutes after it goes
  out. The knob shows the chosen speed, not whether the blower is running.
- The knob follows mode changes made from the remote or HA.
- The Proflame integrations report no set point (`null`) in Off/Manual, so the
  knob keeps its own last value, saved across reboots.

### Home Assistant device page (Configuration)

| Entity | Purpose |
| --- | --- |
| **Awake Brightness** (10–100 %, default 100) | Backlight on every screen except Sleep |
| **Sleep Brightness** (0–100 %, default 25) | Backlight on the Sleep screen; set to 0 for a dark screen at night |
| **Sleep Brightness Plugged In** (0–100 %, default 60) | Backlight on the Sleep screen while a knob with a battery is charging or on external power |
| **Room Temperature Source** | `Fireplace` (the remote's reading, default) or `Living room` (`sensor.main_floor_temperature`). Falls back to the fireplace reading if the chosen sensor is unavailable. The option list is compiled into the firmware (`alt_temp_entity`/`alt_temp_label` substitutions); adding a sensor needs a rebuild. |

All three are remembered across reboots and can be changed from the knob
(Brightness) or by HA automations.

## Parts

| Component | Quantity | Notes | Purchase link |
| --- | ---: | --- | --- |
| M5Stack Dial v1.1 (ESP32-S3FN8, 1.28" 240×240 GC9A01, encoder, LiPo connector + charger, 6–36 V in) | 1 | Battery-capable alternative; bought 2026-11-10 | [M5Stack](https://shop.m5stack.com/products/m5stack-dial-v1-1) |
| ELECROW CrowPanel 2.1" ESP32-S3 rotary display (480×480 IPS, ST7701S RGB, CST826 touch, PCF8574 expander, rotary encoder with push) | 1 per fireplace | ESP32-S3, 16 MB flash, 8 MB octal PSRAM, USB-C power | [Amazon B0G3TZGRC4](https://www.amazon.com/dp/B0G3TZGRC4) |
| USB-C 5 V supply | 1 | Wall powered; no battery | — |

## Hardware Notes

The pinout and the ST7701S init sequence come from the working community
firmware
[Jastreb07/elecrow-crowpanel-esphome-thermostat](https://github.com/Jastreb07/elecrow-crowpanel-esphome-thermostat)
(`thermostat_480.yaml`, MIT).

| Function | Pin |
| --- | --- |
| I2C (PCF8574 @0x21, touch @0x15) | SDA GPIO38, SCL GPIO39 |
| Backlight PWM | GPIO6 |
| Panel SPI (init only) | CLK GPIO2, MOSI GPIO1, CS GPIO16 |
| RGB timing | DE 40, HSYNC 15, VSYNC 7, PCLK 41 |
| RGB data | R 46,3,8,18,17 · G 14,13,12,11,10,9 · B 5,45,48,47,21 |
| Encoder A / B | GPIO4 / GPIO42 |
| Encoder push | PCF8574 P5 (active low) |
| LCD power / LCD reset / touch reset / touch INT | PCF8574 P3 / P4 (inverted) / P0 / P2 |

Touch is not configured. The CST826 controller has no upstream ESPHome
component, and this interface does not use touch.

## Firmware

| File | Purpose |
| --- | --- |
| `esphome/fireplace-knob/common.yaml` + `knob_helpers.h` | Behaviour, HA entities, state and the render script (board-independent). All entities are substitutions. |
| `esphome/fireplace-knob/hw-crowpanel21.yaml` / `hw-m5dial.yaml` | Board packages: pins, display driver, encoder and button (call `button_down`/`button_up`). |
| `esphome/fireplace-knob/ui-480.yaml` / `ui-240.yaml` | Fonts and LVGL pages for 480×480 (CrowPanel 2.1") and 240×240 (M5Stack Dial). Same widget ids. |
| `esphome/fireplace-knob-living-room.yaml` | Living room on the **CrowPanel 1.46"**: `proflame_connect_wifi` entities (`switch.living_room_fireplace`, `climate.living_room_fireplace_mode`, `number.living_room_fireplace_flame_height`, `number.living_room_fireplace_fan_speed`, `switch.living_room_fireplace_light`). |
| `esphome/fireplace-dial-basement.yaml` | Basement on the **M5Stack Dial v1.1**: ESP32 X0A controller entities (`*.basement_fireplace_*`), 1° steps. |
| `esphome/fireplace-knob-spare.yaml` | The original CrowPanel 2.1", offline since 2026-11-08 (living room entities). |

`base.yaml` sits in a subdirectory so the Device Builder does not list it as a
device. Credentials come from Device Builder `secrets.yaml`:
`fireplace_knob_api_key`, `fireplace_knob_ota_password`,
`fireplace_knob_ap_password`, and the shared `wifi_ssid`/`wifi_password`.

Tunable substitutions in `base.yaml` include `temp_min`/`temp_max`,
`temp_step`, `long_press`, `dim_after_s`, `off_after_s`, `dim_brightness`,
`thermostat_preset`, and `rotation_sign`. Set `rotation_sign` to `"-1"` if
clockwise turns the value down.

## First Flash

The board has no ESPHome firmware when it arrives, so the first flash must be
over USB.

1. In the ESPHome Device Builder, open **fireplace-knob-spare** (CrowPanel 2.1") and
   choose **Install → Manual download → Factory format**. Alternatively, use the
   prebuilt `.factory.bin`.
2. Connect the CrowPanel to a computer by USB-C. Open
   <https://web.esphome.io> in Chrome or Edge, click **Connect**, select the
   serial port, and choose **Install** with the factory `.bin`. If the port does
   not appear or the flash fails, hold the board's **BOOT** button while
   plugging it in.
3. The device joins Wi-Fi with the shared credentials. In Home Assistant, it
   appears under **Settings → Devices & services** as a discovered ESPHome
   device. Add it with the API encryption key from `secrets.yaml`.
4. **Required:** open the ESPHome integration entry for the knob, choose
   **Configure**, and enable **Allow the device to perform Home Assistant
   actions**. Without this setting the screen updates, but every command is
   dropped.
5. Later updates install over Wi-Fi (OTA) from the Device Builder.

## Testing

1. Before connecting to Home Assistant, the Sleep screen shows `--` and Main
   shows **OFFLINE**. This confirms that the panel initialisation and backlight
   work.
2. From Sleep, turn the knob: Set Point should open without changing the
   value; pause, then turn again and the value should move. Clockwise should raise it; if not, set
   `rotation_sign: "-1"`. Wait 10 s: it should go to Sleep.
3. Tap through Main → Settings → each item and back. Hold to switch the
   fireplace on and off. Confirm each change in Home Assistant.
4. Change the fan, light, mode and brightness. Check the HA entities and the
   two brightness sliders on the device page.

## Safety Notes

- The knob only calls Home Assistant actions. Fireplace safety, including the
  IFC, the pilot, and the remote taking priority, remains with the fireplace
  controller.
- A long press (or Power in Settings) is the only input that can light the
  fireplace.

## Revisions

| Date | Change |
| --- | --- |
| 2026-12-12 | Living room and basement controls swapped: the CrowPanel 1.46" (was `fireplace-knob-basement`) now runs the living room as `fireplace-knob-living-room`, and the M5Stack Dial (was `fireplace-dial-living-room`) runs the basement as `fireplace-dial-basement`. The unused CrowPanel 2.1" config gave up its name and became `fireplace-knob-spare`. Entries below use the old names. |
| 2026-11-07 | Initial firmware for the living-room fireplace, flashed over USB and adopted in HA ("Allow actions" enabled). |
| 2026-12-06 | Turning the fireplace on or off from the knob shows a spinner in place of the flame icon and "Turning on" / "Turning off" in the status row until the fireplace reports the new state (or 45 s pass). |
| 2026-12-06 | Dial battery detection: a full cell on USB was reported as "no battery". The INA219 reading pins at its range limit while the charger is finished (from 4.20 V until it restarts near 4.09 V), and the firmware took any pinned reading for an unplugged cell. A pinned reading now counts as "no current"; only an unsteady voltage (> 50 mV over 6 s) means no cell. |
| 2026-12-06 | `fast_connect: true` on the M5Stack Dial as well (`hw-m5dial.yaml`). |
| 2026-12-06 | Faster reconnect after sleep on the CrowPanel 1.46: `fast_connect: true` (no all-channel Wi-Fi scan). New diagnostic sensor **Reconnect Time**: seconds from a wake out of idle sleep until Home Assistant is connected again. |
| 2026-12-06 | Loading-screen error redesigned: alert icon, a title ("No connection", "Fireplace offline" or "No fireplace data"), one line saying what is wrong, and "Tap: retry / Hold: restart" (larger type: title in the toast font, the rest in the body font). Tap shows the spinner and waits again; a hold counts down and restarts the knob. The screen still clears by itself as soon as the data arrives. |
| 2026-12-06 | No input while the HA link is down: after a wake from idle sleep the "Connecting to Home Assistant" overlay shows at once and turns, taps and holds are ignored until HA is connected again (the turn or press that woke it only wakes it). The same applies whenever the overlay is up. |
| 2026-12-06 | Reconnecting to Home Assistant is an overlay ("Connecting to Home Assistant" with a spinner) over whatever screen is showing, once the link has been down 5 s (`reconnect_overlay_ms`); it replaces the "Connecting" status row and message lines. The full loading screen remains only for a boot with no data yet. |
| 2026-12-06 | Firmware updates show on the knob: "Installing update NN%" over the current screen at Awake brightness, then "Update done / Restarting" (or "Update failed"). |
| 2026-12-06 | Sleep screen always shows the battery icon and percentage (knobs with a battery), in the same place as on Main; before it showed only a bolt/plug while on external power. |
| 2026-12-06 | Plugging in or unplugging a knob with a battery wakes it, shows Main and restarts the idle timers (at once; 2.5 s only when plugged in with a full cell). |
| 2026-12-06 | Main screen: battery indicator moved to the bottom (same place as the charging icon on the Sleep screen), fan/light icons to the top. |
| 2026-12-06 | Sleep screen is brighter on external power: knobs with a battery fitted use **Sleep Brightness Plugged In** (HA setting, default 60 %) on the Sleep screen while charging or plugged in; on battery the normal Sleep Brightness applies. |
| 2026-12-06 | Battery percentage checked against the cell voltage. The charge counter alone read 96 % at 3.5 V after a night in which the knob drained without counting. The saved count is now kept at boot only if it is within 20 points of the voltage-based estimate (`knob_lipo_pct`: open-circuit voltage from 0.2 Ω, LiPo curve), a count more than 15 points off drifts toward it at 1 point/minute while awake, and re-seeding uses the same curve instead of a straight 3.45-4.15 V line. |
| 2026-12-06 | Sleep screen: the crossed-flame icon and the set point / flame line are now white like the temperature (they were dark grey and unreadable at the Sleep brightness); both stay orange while the fireplace is on. Basement UI rotation set to 2° counter-clockwise. |
| 2026-12-06 | Basement knob UI rotated 3° counter-clockwise (`ui_rotation_ccw_deg` in `fireplace-knob-basement.yaml`) to line up with the housing. |
| 2026-12-06 | Mode is kept across off/on. Both fireplaces report `Manual` for a moment while turning off (and on), and the knob adopted it, so the next turn-on lit in Manual. A reported mode is now adopted only after it has lasted 6 s while the fireplace is burning (`sync_mode`, `mode_settle_ms`), and reports are ignored for 12 s after the knob lights the fireplace. |
| 2026-12-06 | Hold to turn the fireplace on/off now counts down from 2 instead of 3 (`hold_count`), about 2 s in total, on every knob. |
| 2026-12-03 | Basement CrowPanel 1.46: one step per knob click. Its encoder clicks every half quadrature cycle, and ESPHome's default `resolution: 1` counted only whole cycles, so two clicks made one step. `hw-crowpanel146.yaml` now sets `resolution: 2`. Basement set point now moves in whole 1° steps like the living room (was 0.5°); a set point left between whole degrees snaps to the next whole degree on the first click. |
| 2026-12-01 | Turn-to-open fix: the 2026-11-20 settle window slid forward with every click, so a steady turn (or turns with short pauses) was swallowed and never changed the value. Now only the opening click (plus clicks within a fixed 150 ms of it) is ignored; every later click changes the set point/flame. |
| 2026-11-20 | Turning on Sleep/Main only opens Set Point: the opening burst of clicks (until a 0.5 s pause, `turn_settle_ms`) changes nothing, so the current value is seen first. |
| 2026-11-20 | Sleep screen shows the set point line (same text and place as on Main) under the room temperature; Dial charging bolt moved below it. |
| 2026-11-10 | Light-sleep fix: the wake pins were left level-triggered after each slice, so a button held > 300 ms after a wake stormed ESPHome's GPIO ISR and tripped the interrupt watchdog (found from the on-device crash record). Hold is now a 3 s countdown ("Turning ON in 3…") that toggles at 0; releasing earlier aborts and is not a tap. Display Off disabled on the Dial. State machines documented in `behavior.md`. |
| 2026-11-10 | Battery mode on the M5Stack Dial: HOLD (GPIO46) asserted at boot and released after 30 s idle; on battery that powers the Dial off (tap powers it on), on USB it is a no-op. Cached temperature/fireplace state shown on boot. CrowPanel battery plan retired (`components.md`, `power.md`). |
| 2026-11-10 | Settings redesigned as an icon arc with live preview (pages 2–9 all draw on `page_value`; `page_settings` removed). Compact wording and split value line on 240×240. Fireplace dongle moved IP → HA entry fixed and DHCP reservations added. |
| 2026-11-10 | Split into common/hw/ui packages. Added the M5Stack Dial v1.1 (`hw-m5dial.yaml`, `ui-240.yaml`): 240×240 layout with bigger relative type, no hint lines, three settings rows. Flashed over USB from the laptop via esptool, adopted in HA, "allow actions" enabled. Hold now toggles on **release** after 0.7–3 s; a press longer than 3 s is ignored as stuck (both boards). |
| 2026-11-07 | Cold-boot fix: the boot sequence now pulses the LCD reset low for 100 ms (as Elecrow's factory `Board21.h` does) in one blocking lambda before the display driver runs. Without the pulse a power-cycled panel showed coloured noise; with the pulse as separate `delay:` steps the driver initialised the panel while it was still in reset (black). |
| 2026-11-07 | Display Off: Sleep + fireplace off for 30 s turns the backlight off and enables Wi-Fi modem sleep (`esp_wifi_set_ps`). Battery research recorded in `power.md`. |
| 2026-11-07 | Sleep after 10 s; HA-connected check uses the state-subscription test and is re-polled, so OFFLINE no longer sticks after a reconnect; Main never wraps. |
| 2026-11-07 | New UI: Sleep/Main/Set Point/Settings flow, Brightness and Room Temperature Source settings in HA. OTA installed. |
| 2026-11-07 | Mode screen (Manual/Thermostat/Smart) with per-mode screen lists, a Flame screen for Manual, and Fan in every mode. OTA installed. |
| 2026-11-07 | Hardware feedback: header icons overlapped their titles, so the icon + text rows are now auto-centred flex rows. The panel drifted and glitched, so the firmware now uses PSRAM XIP, `LCD_RGB_RESTART_IN_VSYNC`, IRAM-safe RGB ISR, 64-byte cache lines, and a 16 MHz pclk. OTA installed; drift fix awaiting confirmation. |
