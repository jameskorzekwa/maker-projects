#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace snow {
struct CalibrationRequest {
  uint64_t id{0};
  uint32_t issued{0}, expires{0};
  float depth{0};
};

// One atomic NVS blob, with explicit schema and a checksum over all fields.
// No independent restoring globals can produce a mixed baseline/ack pair.
struct CalibrationRecord {
  uint64_t id{0};
  uint32_t version{1}, at{0};
  float baseline{36}, distance{0};
  uint32_t checksum{0}, reserved{0};
};
inline uint32_t record_checksum(const CalibrationRecord &r) {
  uint32_t b, d;
  std::memcpy(&b, &r.baseline, sizeof(b));
  std::memcpy(&d, &r.distance, sizeof(d));
  uint32_t hash = 2166136261U;
  for (auto word : {uint32_t(r.id), uint32_t(r.id >> 32), r.version,
                    r.at, b, d, r.reserved}) {
    for (int i = 0; i < 4; ++i) {
      hash = (hash ^ (word & 255)) * 16777619U;
      word >>= 8;
    }
  }
  return hash;
}
inline bool valid_raw(float x) {
  return std::isfinite(x) && x > 300.0f / 25.4f && x < 5000.0f / 25.4f;
}
inline bool valid_record(const CalibrationRecord &r) {
  return r.version == 1 && r.reserved == 0 && r.id != 0 && r.at != 0 &&
         valid_raw(r.distance) && std::isfinite(r.baseline) &&
         r.baseline >= r.distance && r.baseline <= 5000.0f / 25.4f &&
         r.baseline - r.distance <= 120 &&
         r.checksum == record_checksum(r);
}
// The adapter operates only on this calibration blob, never on the global
// ESPHome preference queue. Re-open/readback must bypass any pending cache.
template<class Store>
bool persist_calibration(Store &store, const CalibrationRecord &r) {
  if (!valid_record(r) || !store.write(r) || !store.commit()) return false;
  CalibrationRecord verified{};
  return store.read(verified) && valid_record(verified) &&
         verified.id == r.id && verified.version == r.version &&
         verified.at == r.at && verified.baseline == r.baseline &&
         verified.distance == r.distance && verified.checksum == r.checksum &&
         verified.reserved == r.reserved;
}
inline bool decimal_id(const char *s, uint64_t &value) {
  value = 0;
  if (!s || !*s || std::strlen(s) > 20) return false;
  for (; *s; ++s) {
    if (*s < '0' || *s > '9') return false;
    const unsigned digit = *s - '0';
    if (value > (UINT64_MAX - digit) / 10) return false;
    value = value * 10 + digit;
  }
  return value != 0;
}

class CalibrationPolicy {
 public:
  bool restore(const CalibrationRecord &r) {
    if (!valid_record(r)) return false;
    record_ = r;
    return true;
  }
  float baseline() const { return record_.baseline; }
  const CalibrationRecord &record() const { return record_; }
  bool pending() const { return pending_; }
  uint64_t request_id() const { return request_.id; }
  const char *accept(CalibrationRequest r, bool clock, uint32_t now, uint32_t ms) {
    if (r.id == record_.id && r.id != 0) return "replay";
    if (r.id == 0 || r.id < record_.id) return "old id";
    if (pending_ && r.id == request_.id) return "pending";
    if (attempted_) return "already attempted this boot";
    if (!clock || r.issued > now || now >= r.expires ||
        r.expires <= r.issued || r.expires - r.issued > 28800)
      return "invalid time";
    if (!std::isfinite(r.depth) || r.depth < 0 || r.depth > 120)
      return "invalid depth";
    request_ = r;
    attempted_ = pending_ = true;
    accepted_ms_ = ms;
    reset_frames();
    return nullptr;
  }
  void reset_frames() { count_ = 0; }
  // Called only for valid UART frames after the wake policy's warm-up guard.
  // The same fresh five-frame median is used for raw, calibrated and scheduler.
  bool frame(int mm, float &inches) {
    if (mm <= 300 || mm >= 5000 || count_ >= 5) return false;
    frames_[count_++] = mm;
    if (count_ != 5) return false;
    std::sort(frames_, frames_ + 5);
    inches = frames_[2] / 25.4f;
    return true;
  }
  const char *timeout(bool clock, uint32_t now, uint32_t ms) {
    if (!pending_) return nullptr;
    if (!clock || now >= request_.expires || now < request_.issued ||
        ms - accepted_ms_ >= 12000U) {
      pending_ = false;
      return "expired or sampling timeout";
    }
    return nullptr;
  }
  template<class Save>
  const char *apply(float distance, bool clock, uint32_t now, uint32_t ms, Save save) {
    if (!pending_ || count_ != 5) return "fresh sample required";
    if (distance != frames_[2] / 25.4f) return "fresh sample mismatch";
    if (const auto *error = timeout(clock, now, ms)) return error;
    pending_ = false;
    CalibrationRecord next{};
    next.id = request_.id;
    next.at = now;
    next.distance = distance;
    next.baseline = distance + request_.depth;
    next.checksum = record_checksum(next);
    if (!valid_record(next)) return "baseline outside physical range";
    if (!save(next)) return "persistence failed";
    record_ = next;
    return nullptr;
  }
  float snow_depth(float distance) const {
    return std::max(0.0f, std::round((baseline() - distance) * 2) / 2);
  }
 private:
  CalibrationRecord record_{};
  CalibrationRequest request_{};
  bool attempted_{false}, pending_{false};
  uint32_t accepted_ms_{0};
  unsigned count_{0};
  int frames_[5]{};
};
inline CalibrationPolicy &calibration() {
  static CalibrationPolicy value;
  return value;
}
inline std::string calibration_result(const CalibrationRecord &r) {
  char result[200];
  std::snprintf(result, sizeof(result),
                "{\"id\":\"%llu\",\"status\":\"applied\",\"baseline\":%.4f,"
                "\"distance\":%.4f,\"at\":%lu}",
                static_cast<unsigned long long>(r.id), r.baseline, r.distance,
                static_cast<unsigned long>(r.at));
  return result;
}
inline std::string calibration_error(uint64_t id, const char *status, const char *reason) {
  char result[200];
  std::snprintf(result, sizeof(result), "{\"id\":\"%llu\",\"status\":\"%s\",\"reason\":\"%.80s\"}",
                static_cast<unsigned long long>(id), status, reason);
  return result;
}
}  // namespace snow

#ifndef SNOW_NATIVE_TEST
#include "nvs.h"
#include "esphome/components/json/json_util.h"
namespace snow {
class CalibrationNvsStore {
 public:
  ~CalibrationNvsStore() { close(); }
  bool write(const CalibrationRecord &r) {
    close();
    if (nvs_open("snow_cal", NVS_READWRITE, &handle_) != ESP_OK) return false;
    opened_ = true;
    return nvs_set_blob(handle_, "record_v1", &r, sizeof(r)) == ESP_OK;
  }
  bool commit() { return opened_ && nvs_commit(handle_) == ESP_OK; }
  bool read(CalibrationRecord &r) {
    // Close the writer and use a new read-only handle; no ESPPreferenceObject
    // cache or unrelated queued preference write participates in this result.
    close();
    if (nvs_open("snow_cal", NVS_READONLY, &handle_) != ESP_OK) return false;
    opened_ = true;
    size_t length = sizeof(r);
    return nvs_get_blob(handle_, "record_v1", &r, &length) == ESP_OK &&
           length == sizeof(r);
  }
 private:
  void close() {
    if (opened_) nvs_close(handle_);
    opened_ = false;
  }
  nvs_handle_t handle_{};
  bool opened_{false};
};
inline void restore_calibration() {
  CalibrationNvsStore store;
  CalibrationRecord stored{};
  if (store.read(stored)) calibration().restore(stored);
}
inline bool save_calibration(const CalibrationRecord &r) {
  CalibrationNvsStore store;
  return persist_calibration(store, r);
}
inline bool parse_calibration(const std::string &payload, CalibrationRequest &r) {
  if (payload.size() > 255) return false;
  return esphome::json::parse_json(payload, [&](JsonObject root) -> bool {
    // is<uint32_t> rejects floats, strings, negatives and overflow.
    if (!root["id"].is<const char *>() ||
        !decimal_id(root["id"].as<const char *>(), r.id)) return false;
    if (root.size() != 5 || !root["v"].is<uint32_t>() || root["v"].as<uint32_t>() != 1 ||
        !root["issued"].is<uint32_t>() || !root["expires"].is<uint32_t>() ||
        !root["depth"].is<float>()) return false;
    r.issued = root["issued"].as<uint32_t>();
    r.expires = root["expires"].as<uint32_t>();
    r.depth = root["depth"].as<float>();
    return true;
  });
}
}  // namespace snow
#endif
