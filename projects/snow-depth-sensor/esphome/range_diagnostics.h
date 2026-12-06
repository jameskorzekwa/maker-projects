#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace snow {

// Observational counters only: no range acceptance, calibration, or sleep logic.
// Reset each boot; capped counters avoid overflow during a long maintenance hold.
class RangeDiagnostics {
 public:
  void reset() { *this = RangeDiagnostics{}; }
  void packet(size_t bytes) {
    add(packets_, 1);
    add(bytes_, bytes);
  }
  void frame(int mm, bool accepted) {
    add(frames_, 1);
    last_mm_ = mm;
    if (mm <= 300) add(short_, 1);
    else if (mm >= 5000) add(no_target_, 1);
    else add(in_range_, 1);
    if (accepted) add(accepted_, 1);
  }
  std::string summary() const {
    char text[224];
    std::snprintf(text, sizeof(text),
                  "packets=%u bytes=%u frames=%u in_range=%u short=%u "
                  "no_target=%u accepted=%u last_mm=%d",
                  static_cast<unsigned>(packets_), static_cast<unsigned>(bytes_),
                  static_cast<unsigned>(frames_), static_cast<unsigned>(in_range_),
                  static_cast<unsigned>(short_), static_cast<unsigned>(no_target_),
                  static_cast<unsigned>(accepted_), last_mm_);
    return text;
  }
 private:
  static void add(uint32_t &value, size_t amount) {
    constexpr uint32_t CAP = 999999;
    value = amount >= CAP - value ? CAP : value + static_cast<uint32_t>(amount);
  }
  uint32_t packets_{0}, bytes_{0}, frames_{0}, in_range_{0};
  uint32_t short_{0}, no_target_{0}, accepted_{0};
  int last_mm_{-1};
};

inline RangeDiagnostics &range_diagnostics() {
  static RangeDiagnostics diagnostics;
  return diagnostics;
}
}  // namespace snow
