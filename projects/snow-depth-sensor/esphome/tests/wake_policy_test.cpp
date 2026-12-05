#include "../wake_policy.h"

#include <cassert>
#include <iostream>
#include <limits>

using snow::WakePolicy;

static WakePolicy measured(uint32_t base = 0) {
  WakePolicy p;
  p.start(base);
  p.battery_published(base + 1250, true);
  p.distance_published(base + 3800);
  return p;
}

int main() {
  // Uninitialized automation cannot sleep or accept pre-power UART bytes.
  WakePolicy idle;
  assert(!idle.should_sleep(60000, false));
  assert(!idle.accept_distance(60000, 1000));
  assert(!idle.accept_battery(60000, true));

  // First filtered battery batch is immediate in either mode, even after a
  // failed batch. Normal mode never publishes a second batch in the same boot.
  for (bool maintenance : {false, true}) {
    WakePolicy battery;
    battery.start(0);
    assert(battery.accept_battery(1250, maintenance));
    battery.battery_published(1250, false);
    assert(!battery.battery_ready());
    assert(battery.accept_battery(2500, maintenance));
    battery.battery_published(2500, true);
    assert(battery.battery_ready());
    assert(!battery.accept_battery(3750, maintenance));
    assert(!battery.accept_battery(32500, false));
    assert(!battery.accept_battery(3600000, false));
    assert(!battery.accept_battery(32499, true));
    assert(battery.accept_battery(32500, true));
    battery.battery_published(32500, true);
    assert(!battery.accept_battery(33750, true));
    assert(!battery.accept_battery(62499, true));
    assert(battery.accept_battery(62500, true));
  }

  // Entry doesn't replay cached voltage or reset the reporting clock. Exit
  // immediately restores normal readiness, including after a long awake hold.
  WakePolicy maintenance;
  maintenance.start(0);
  maintenance.observe_connection(200, true);
  maintenance.battery_published(1250, true);
  maintenance.distance_published(3800);
  assert(!maintenance.accept_battery(5000, true));
  assert(!maintenance.should_sleep(60000, true));
  assert(maintenance.accept_battery(60000, true));
  maintenance.battery_published(60000, true);
  assert(maintenance.should_sleep(60000, false));
  assert(maintenance.battery_ready());
  assert(!maintenance.accept_battery(60001, false));
  assert(!maintenance.accept_battery(89999, true));  // quick off/on
  assert(maintenance.accept_battery(90000, true));
  assert(!maintenance.accept_battery(3600000, false));
  assert(maintenance.accept_battery(3600000, true));  // long off/on
  maintenance.battery_published(3600000, false);
  assert(maintenance.accept_battery(3601250, true));  // invalid doesn't defer retry
  maintenance.start(3602000);  // next wake starts a new first-batch allowance
  assert(!maintenance.battery_ready());
  assert(maintenance.accept_battery(3603250, false));

  WakePolicy p;
  p.start(100);
  assert(!p.accept_distance(3099, 1000));
  assert(p.accept_distance(3100, 1000));
  for (int invalid : {0, 299, 300, 5000, 9999})
    assert(!p.accept_distance(3100, invalid));
  assert(p.accept_distance(3100, 301));
  assert(p.accept_distance(3100, 4999));
  p.distance_published(3800);
  assert(!p.accept_distance(3900, 1000));  // Completed sensor batch stays off.

  // Fast connection: both filtered batches AND transmit grace are required.
  p = measured();
  p.observe_connection(200, true);
  assert(!p.should_sleep(5199, false));  // connected grace
  assert(!p.should_sleep(5200, false));  // telemetry grace not yet complete
  assert(p.should_sleep(5300, false));

  // API connection alone and raw/invalid ADC results never suffice.
  p.start(0);
  p.observe_connection(200, true);
  p.battery_published(1250, false);
  p.distance_published(3800);
  assert(!p.battery_ready());
  assert(!p.should_sleep(10000, false));
  p.battery_published(10000, true);
  assert(!p.should_sleep(11499, false));
  assert(p.should_sleep(11500, false));
  p.battery_published(11500, true);  // Repeated callback cannot extend grace.
  assert(p.should_sleep(11500, false));
  p.start(0);
  p.observe_connection(200, true);
  p.battery_published(1250, true);
  assert(!p.should_sleep(10000, false));  // missing distance
  assert(!p.should_sleep(29999, false));
  assert(p.should_sleep(30000, false));

  // Offline deadline even without either measurement; late API can't extend it.
  p.start(0);
  assert(!p.should_sleep(29999, false));
  assert(p.should_sleep(30000, false));
  p.observe_connection(29900, true);
  assert(!p.should_sleep(29999, false));
  assert(p.should_sleep(30000, false));

  // Reconnect restarts subscription grace. Disconnection blocks early sleep.
  p = measured();
  p.observe_connection(200, true);
  p.observe_connection(4000, false);
  assert(!p.should_sleep(6000, false));
  p.observe_connection(6000, true);
  assert(!p.should_sleep(10999, false));
  assert(p.should_sleep(11000, false));

  // Persisted maintenance and in-progress OTA override even the hard deadline.
  p = measured();
  p.observe_connection(200, true);
  assert(!p.should_sleep(60000, true));
  p.ota_begin();
  assert(!p.should_sleep(60000, false));
  p.ota_finished(60000);  // Same recovery on success/error; permit reboot/retry.
  assert(!p.should_sleep(64999, false));
  assert(p.should_sleep(65000, false));
  assert(!p.should_sleep(65000, true));
  p.ota_begin();
  assert(!p.should_sleep(90000, false));

  // Unsigned elapsed arithmetic survives millis() rollover during maintenance.
  const uint32_t base = std::numeric_limits<uint32_t>::max() - 2000;
  p = measured(base);
  p.observe_connection(base + 200, true);
  assert(!p.should_sleep(base + 5299, false));
  assert(p.should_sleep(base + 5300, false));
  p.start(base);
  assert(p.accept_distance(base + 3000, 1000));
  assert(!p.should_sleep(base + 29999, false));
  assert(p.should_sleep(base + 30000, false));
  p.battery_published(base + 1250, true);
  assert(!p.accept_battery(base + 31249, true));
  assert(p.accept_battery(base + 31250, true));
  assert(!p.accept_battery(base + 31250, false));

  std::cout << "wake policy regressions passed\n";
}
