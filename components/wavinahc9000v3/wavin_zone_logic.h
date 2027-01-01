#pragma once

// Pure, dependency-free helpers for the zone layer.
//
// Deliberately free of ESPHome/Arduino headers so the logic can be unit-tested
// natively on a host compiler (see test/test_zone_logic.cpp) instead of only
// being exercised on-device.

#include <cmath>
#include <cstdint>
#include <string>

namespace esphome {
namespace wavinahc9000v3 {

// Parses "3,4" / "3 4" / "3;4" into a channel bitmask (bit0 = channel 1).
// Returns false on a non-numeric token, a channel outside 1..16, or an empty
// result. The input comes straight from user text, so it is treated as
// hostile.
inline bool parse_channel_csv(const std::string &csv, uint16_t &mask_out) {
  uint16_t mask = 0;
  std::string tok;

  auto flush = [&mask, &tok]() -> bool {
    if (tok.empty()) return true;
    int v = 0;
    for (char c : tok) {
      if (c < '0' || c > '9') return false;
      v = v * 10 + (c - '0');
      if (v > 999) return false;
    }
    tok.clear();
    if (v < 1 || v > 16) return false;
    mask |= (uint16_t) (1u << (v - 1));
    return true;
  };

  for (char c : csv) {
    if (c == ',' || c == ';' || c == ' ' || c == '\t') {
      if (!flush()) return false;
    } else {
      tok += c;
    }
  }
  if (!flush()) return false;
  if (mask == 0) return false;
  mask_out = mask;
  return true;
}

inline std::string mask_to_csv(uint16_t mask) {
  std::string out;
  for (uint8_t ch = 1; ch <= 16; ch++) {
    if (mask & (uint16_t) (1u << (ch - 1))) {
      if (!out.empty()) out += ",";
      out += std::to_string((int) ch);
    }
  }
  return out;
}

// The whole trick: bias the setpoint by how far the external sensor disagrees
// with the thermostat, so the AHC-9000's own loop ends up chasing the external
// reading. Clamped so a wild sensor can't drag the setpoint somewhere unsafe.
inline float offset_setpoint(float air_temp, float target, float external, float lo, float hi) {
  float desired = air_temp + (target - external);
  if (desired < lo) desired = lo;
  if (desired > hi) desired = hi;
  return desired;
}

// True when a setpoint write is actually worth sending. MANUAL TEMPERATURE is
// non-volatile inside the AHC-9000, so needless writes wear out its EEPROM.
inline bool should_write_setpoint(bool first_write, float desired, float applied, float deadband, uint32_t now_ms,
                                  uint32_t last_write_ms, uint32_t min_interval_ms) {
  if (first_write) return true;
  float diff = desired - applied;
  if (diff < 0) diff = -diff;
  if (diff < deadband) return false;
  if (last_write_ms != 0 && (uint32_t) (now_ms - last_write_ms) < min_interval_ms) return false;
  return true;
}

// --- Cooling: reversing the actuator polarity -------------------------------

// Persisted, so that a reboot while cooling can still put the original polarity
// back. IDLE means the polarity register is left alone.
enum class CoolingPhase : uint8_t { IDLE = 0, COOLING = 1, RESTORING = 2 };
struct CoolingState {
  uint32_t magic;
  CoolingPhase phase;
  uint8_t baseline_valid;
  uint16_t baseline;  // the register before the first change
  uint16_t owned;     // channels reversed since then; only these are ever written
} __attribute__((packed));

// Which channels to reverse. One that is off, closed by a low setpoint or
// without its thermostat would be open all the time, so it is left out. So is
// one that isn't configured.
struct CoolingChannels {
  uint16_t known{0xFFFF};
  uint16_t in_use{0};

  void add(uint8_t channel, bool seen, bool connected, bool off, float target, float min_setpoint) {
    const uint16_t bit = (uint16_t) (1u << (channel - 1));
    if (!seen || (connected && std::isnan(target))) {
      known &= (uint16_t) ~bit;
    } else if (connected && !off && target > min_setpoint) {
      in_use |= bit;
    }
  }
};

// Relative to the baseline, so normally open actuators are reversed just like
// normally closed ones. A channel not in `known` keeps its current direction
// until its state has been read.
inline uint16_t cooling_polarity(const CoolingState &s, uint16_t current, uint16_t known, uint16_t in_use) {
  const uint16_t reversed = (uint16_t) ((in_use & known) | ((current ^ s.baseline) & ~known));
  return (uint16_t) ((current & ~s.owned) | ((s.baseline ^ reversed) & s.owned));
}

// Whether a channel's actuator is driven open. The controller's output bit
// means "colder than the setpoint" and does not follow the polarity.
inline bool valve_open(bool colder_than_setpoint, bool reversed) { return colder_than_setpoint != reversed; }

enum class CoolingResult : uint8_t { UNCHANGED, WRITTEN, NOT_READ, NOT_SAVED, NOT_CONFIRMED };

// Brings the register in line with the phase. What is needed to undo a change is
// saved before the change is written. `current` returns the last value read.
template<typename Read, typename Write, typename Save>
CoolingResult cooling_step(CoolingState &s, uint16_t known, uint16_t in_use, uint16_t &current, Read read, Write write,
                           Save save) {
  if (!read(current)) return CoolingResult::NOT_READ;
  const bool cooling = s.phase == CoolingPhase::COOLING;
  CoolingState next = s;
  if (!next.baseline_valid) {
    next.baseline = current;
    next.baseline_valid = 1;
    next.owned = 0;
  }
  if (cooling) next.owned |= (uint16_t) (in_use & known);
  if (next.baseline_valid != s.baseline_valid || next.owned != s.owned) {
    const CoolingState before = s;
    s = next;
    if (!save()) {
      s = before;
      return CoolingResult::NOT_SAVED;
    }
  }

  auto result = CoolingResult::UNCHANGED;
  const uint16_t wanted = cooling_polarity(s, current, cooling ? known : 0xFFFF, cooling ? in_use : 0);
  if (wanted != current) {
    write(wanted);
    if (!read(current) || current != wanted) return CoolingResult::NOT_CONFIRMED;
    result = CoolingResult::WRITTEN;
  }
  if (!cooling) {
    s.phase = CoolingPhase::IDLE;
    s.baseline_valid = 0;
    save();
  }
  return result;
}

}  // namespace wavinahc9000v3
}  // namespace esphome
