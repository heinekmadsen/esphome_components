#pragma once

// Pure, dependency-free helpers for the zone layer.
//
// Deliberately free of ESPHome/Arduino headers so the logic can be unit-tested
// natively on a host compiler (see test/test_zone_logic.cpp) instead of only
// being exercised on-device.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace esphome {
namespace wavinahc9000v4 {

// Fixed pool size. Entities are compile-time in ESPHome, so the pool is compiled once and
// individual slots are populated at runtime from Home Assistant.
static constexpr uint8_t WAVIN_MAX_ZONES = 16;
static constexpr uint8_t WAVIN_ZONE_NAME_LEN = 24;

// Persisted-to-NVS zone configuration. POD only, no pointers/std::string, so it can be
// written as a flat blob. Fast-changing runtime state deliberately lives in ZoneRuntime
// instead, so it never triggers a flash write.
struct ZoneConfigPod {
  uint16_t channel_mask;             // bit0 = channel 1 ... bit15 = channel 16
  float target_c;
  uint8_t enabled;
  char name[WAVIN_ZONE_NAME_LEN];
} __attribute__((packed));

struct ZonesBlob {
  uint32_t magic;
  uint16_t version;
  uint16_t reserved;
  ZoneConfigPod zones[WAVIN_MAX_ZONES];
} __attribute__((packed));

static constexpr uint32_t WAVIN_ZONES_MAGIC = 0x5A4E5731;  // "ZNW1"
// Bumped whenever ZonesBlob changes shape. A mismatch reinitialises the blob,
// so saved targets fall back to their defaults once rather than being misread.
static constexpr uint16_t WAVIN_ZONES_VERSION = 2;

// ---------------------------------------------------------------------------
// Compact persisted form, used on ESP8266 only.
//
// ESP8266 preferences are a few hundred bytes: the RTC area is 96 words (+32)
// shared with every other component, and the flash area is 128 words. The full
// ZonesBlob above is 126 words, which can never be allocated there, so nothing
// would be restored. This form keeps only what cannot be re-derived from the
// YAML - channel mask, target and on/off - and drops the names: static rooms take
// their name from the config on every boot, and the
// automatic zones rebuild their own "Zone (1+2)" name from the channels. 84 bytes = 21 words (+1 CRC).
// ---------------------------------------------------------------------------
struct ZoneCompactPod {
  uint16_t channel_mask;
  int16_t target_dc;  // target in tenths of a degree C; 0 = unset
  uint8_t enabled;
} __attribute__((packed));

struct ZonesCompactBlob {
  uint16_t version;
  uint16_t reserved;
  ZoneCompactPod zones[WAVIN_MAX_ZONES];
} __attribute__((packed));

static constexpr uint32_t WAVIN_ZONES_COMPACT_TYPE = 0x5A4E5732;  // "ZNW2"
static constexpr uint16_t WAVIN_ZONES_COMPACT_VERSION = 1;

static constexpr float WAVIN_ZONE_DEFAULT_TARGET_C = 21.0f;

inline void zones_pack(const ZonesBlob &in, ZonesCompactBlob &out) {
  std::memset(&out, 0, sizeof(out));
  out.version = WAVIN_ZONES_COMPACT_VERSION;
  for (uint8_t i = 0; i < WAVIN_MAX_ZONES; i++) {
    const ZoneConfigPod &z = in.zones[i];
    out.zones[i].channel_mask = z.channel_mask;
    out.zones[i].enabled = z.enabled ? 1 : 0;
    long dc = 0;
    if (!std::isnan(z.target_c)) {
      dc = std::lround(z.target_c * 10.0f);
      if (dc < 0) dc = 0;
      if (dc > 32767) dc = 32767;
    }
    out.zones[i].target_dc = (int16_t) dc;
  }
}

// Rebuilds the in-RAM blob. Everything not stored (names) is reset to a sane
// default, so names come back empty and the "Zone (1+2)" label is derived from the channels.
inline void zones_unpack(const ZonesCompactBlob &in, ZonesBlob &out) {
  std::memset(&out, 0, sizeof(out));
  out.magic = WAVIN_ZONES_MAGIC;
  out.version = WAVIN_ZONES_VERSION;
  for (uint8_t i = 0; i < WAVIN_MAX_ZONES; i++) {
    ZoneConfigPod &z = out.zones[i];
    z.channel_mask = in.zones[i].channel_mask;
    z.enabled = in.zones[i].enabled ? 1 : 0;
    z.target_c = in.zones[i].target_dc > 0 ? (float) in.zones[i].target_dc / 10.0f : WAVIN_ZONE_DEFAULT_TARGET_C;
  }
}

// ---------------------------------------------------------------------------
// Minimal string builder with the `<<` call sites used by the YAML generator
// and the topology JSON. std::ostringstream/istringstream drag the libstdc++
// iostream + locale code into the image, which costs ~185 KB of flash and
// ~10 KB of RAM on an ESP8266 (the 1 MB modules cannot even OTA that).
// ---------------------------------------------------------------------------
struct Fixed {
  float value;
  int precision;
};

struct StrBuf {
  std::string buf;
  StrBuf &operator<<(const char *s) {
    buf += s;
    return *this;
  }
  StrBuf &operator<<(const std::string &s) {
    buf += s;
    return *this;
  }
  StrBuf &operator<<(char c) {
    buf += c;
    return *this;
  }
  StrBuf &operator<<(int v) {
    buf += std::to_string(v);
    return *this;
  }
  StrBuf &operator<<(unsigned v) {
    buf += std::to_string(v);
    return *this;
  }
  // Same output as `ostream << std::fixed << std::setprecision(n) << value`.
  StrBuf &operator<<(Fixed f) {
    char tmp[48];
    std::snprintf(tmp, sizeof(tmp), "%.*f", f.precision, (double) f.value);
    buf += tmp;
    return *this;
  }
  const std::string &str() const { return buf; }
};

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

}  // namespace wavinahc9000v4
}  // namespace esphome
