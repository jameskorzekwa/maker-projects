#include "../range_diagnostics.h"

#include <cassert>
#include <limits>
#include <string>

int main() {
  snow::RangeDiagnostics d;
  assert(d.summary().find("packets=0 bytes=0 frames=0") != std::string::npos);
  assert(d.summary().find("last_mm=-1") != std::string::npos);
  d.packet(6);
  d.frame(5000, false);
  d.frame(300, false);
  d.frame(850, false);  // e.g. valid frame during warmup.
  d.frame(851, true);
  assert(d.summary().find("frames=4 in_range=2 short=1 no_target=1 accepted=1") !=
         std::string::npos);
  assert(d.summary().find("last_mm=851") != std::string::npos);
  d.packet(std::numeric_limits<size_t>::max());
  assert(d.summary().find("bytes=999999") != std::string::npos);
  d.packet(6);
  assert(d.summary().find("bytes=999999") != std::string::npos);
  assert(d.summary().size() < 255);
  d.reset();
  assert(d.summary().find("packets=0 bytes=0 frames=0") != std::string::npos);
  assert(d.summary().find("last_mm=-1") != std::string::npos);
}
