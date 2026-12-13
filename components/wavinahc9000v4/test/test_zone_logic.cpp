// Host-side unit tests for the pure zone logic.
//
//   g++ -std=c++17 -Wall -Werror -I.. -o t test_zone_logic.cpp && ./t
//
// These call the same functions the firmware calls, so a regression here is a
// real regression on-device.

#include "wavin_zone_logic.h"

#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <sstream>

using namespace esphome::wavinahc9000v4;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, msg)                                                 \
  do {                                                                   \
    g_checks++;                                                          \
    if (!(cond)) {                                                       \
      std::printf("  FAIL: %s  (%s:%d)\n", msg, __FILE__, __LINE__);     \
      g_failures++;                                                      \
    }                                                                    \
  } while (0)

static void test_parse_channel_csv() {
  std::printf("parse_channel_csv\n");
  uint16_t m = 0;

  CHECK(parse_channel_csv("1", m) && m == 0x0001, "single channel 1");
  CHECK(parse_channel_csv("16", m) && m == 0x8000, "single channel 16");
  CHECK(parse_channel_csv("3,4", m) && m == 0x000C, "joined room 3,4");
  CHECK(parse_channel_csv("3, 4", m) && m == 0x000C, "tolerates spaces after comma");
  CHECK(parse_channel_csv("3 4", m) && m == 0x000C, "space separated");
  CHECK(parse_channel_csv("4;3", m) && m == 0x000C, "semicolon separated, order independent");
  CHECK(parse_channel_csv("1,1,1", m) && m == 0x0001, "duplicates collapse");
  CHECK(parse_channel_csv(" 2 , 5 ", m) && m == 0x0012, "leading/trailing whitespace");
  CHECK(parse_channel_csv("3,", m) && m == 0x0004, "trailing comma tolerated");

  // Hostile / malformed input must be rejected, not silently coerced.
  CHECK(!parse_channel_csv("", m), "empty string rejected");
  CHECK(!parse_channel_csv("   ", m), "whitespace-only rejected");
  CHECK(!parse_channel_csv("0", m), "channel 0 rejected");
  CHECK(!parse_channel_csv("17", m), "channel 17 rejected");
  CHECK(!parse_channel_csv("-1", m), "negative rejected");
  CHECK(!parse_channel_csv("3,abc", m), "non-numeric token rejected");
  CHECK(!parse_channel_csv("1,99", m), "out-of-range in list rejects whole list");
  CHECK(!parse_channel_csv("1.5", m), "decimal rejected");

  // A rejected parse must not clobber the caller's mask.
  uint16_t keep = 0xBEEF;
  parse_channel_csv("nonsense", keep);
  CHECK(keep == 0xBEEF, "output untouched on failure");
}

static void test_mask_to_csv() {
  std::printf("mask_to_csv\n");
  CHECK(mask_to_csv(0x0000) == "", "empty mask");
  CHECK(mask_to_csv(0x0001) == "1", "channel 1");
  CHECK(mask_to_csv(0x8000) == "16", "channel 16");
  CHECK(mask_to_csv(0x000C) == "3,4", "joined room");
  CHECK(mask_to_csv(0xFFFF) == "1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16", "all channels");

  uint16_t m = 0;
  CHECK(parse_channel_csv(mask_to_csv(0x1234), m) && m == 0x1234, "round-trip 0x1234");
}

static void test_offset_setpoint() {
  std::printf("offset_setpoint\n");

  // External sensor reads colder than the thermostat -> ask the AHC for more heat.
  CHECK(std::fabs(offset_setpoint(22.0f, 21.0f, 20.0f, 5.0f, 35.0f) - 23.0f) < 1e-4f, "cold external biases up");
  // External warmer than the thermostat -> ask for less.
  CHECK(std::fabs(offset_setpoint(22.0f, 21.0f, 23.0f, 5.0f, 35.0f) - 20.0f) < 1e-4f, "warm external biases down");
  // Sensors agree -> behaves exactly like a plain setpoint.
  CHECK(std::fabs(offset_setpoint(21.0f, 21.0f, 21.0f, 5.0f, 35.0f) - 21.0f) < 1e-4f, "no bias when in agreement");
  CHECK(std::fabs(offset_setpoint(19.5f, 22.0f, 19.5f, 5.0f, 35.0f) - 22.0f) < 1e-4f, "agreement at any value");

  // Clamping stops a faulty sensor dragging the setpoint somewhere dangerous.
  CHECK(std::fabs(offset_setpoint(22.0f, 21.0f, -50.0f, 5.0f, 35.0f) - 35.0f) < 1e-4f, "clamped to max");
  CHECK(std::fabs(offset_setpoint(22.0f, 21.0f, 99.0f, 5.0f, 35.0f) - 5.0f) < 1e-4f, "clamped to min");

  // The bias tracks the *difference*, so absolute thermostat error cancels out.
  float a = offset_setpoint(25.0f, 21.0f, 20.0f, 5.0f, 35.0f);
  float b = offset_setpoint(18.0f, 21.0f, 13.0f, 5.0f, 35.0f);
  CHECK(std::fabs(a - b) < 1e-4f, "same 1C gap gives same correction regardless of offset");
}

static void test_should_write_setpoint() {
  std::printf("should_write_setpoint\n");
  const float deadband = 0.3f;
  const uint32_t interval = 600000;  // 10 min

  CHECK(should_write_setpoint(true, 21.0f, NAN, deadband, 0, 0, interval), "first write always allowed");
  CHECK(!should_write_setpoint(false, 21.0f, 21.0f, deadband, 1000000, 500000, interval), "identical suppressed");
  CHECK(!should_write_setpoint(false, 21.2f, 21.0f, deadband, 1000000, 500000, interval), "sub-deadband suppressed");
  CHECK(!should_write_setpoint(false, 22.0f, 21.0f, deadband, 600000, 500000, interval),
        "big change still rate-limited inside the interval");
  CHECK(should_write_setpoint(false, 22.0f, 21.0f, deadband, 1200000, 500000, interval),
        "big change allowed after the interval");
  CHECK(should_write_setpoint(false, 20.0f, 21.0f, deadband, 1200000, 500000, interval),
        "negative delta uses absolute value");

  // Protecting the AHC-9000's EEPROM is the point: a drifting sensor polled
  // every 10 s must not produce a write per poll.
  int writes = 0;
  float applied = 21.0f;
  uint32_t last = 0;
  for (uint32_t t = 10000; t <= 3600000; t += 10000) {
    float desired = 21.0f + 2.0f * (float) std::sin(t / 600000.0);
    if (should_write_setpoint(false, desired, applied, deadband, t, last, interval)) {
      applied = desired;
      last = t;
      writes++;
    }
  }
  CHECK(writes <= 7, "at most ~6 writes/hour despite 360 polls");
  std::printf("    (1 h of 10 s polling produced %d setpoint writes)\n", writes);
}

// The compact form exists so zone state fits ESP8266 preference storage (96
// words of RTC shared with other components). Fail the build if it grows.
static_assert(sizeof(ZonesCompactBlob) == 84, "compact blob layout changed - bump WAVIN_ZONES_COMPACT_VERSION");
static_assert((sizeof(ZonesCompactBlob) + 3) / 4 + 1 <= 24, "compact blob no longer fits ESP8266 preferences");

static ZonesBlob fresh_blob() {
  ZonesBlob b;
  std::memset(&b, 0, sizeof(b));
  b.magic = WAVIN_ZONES_MAGIC;
  b.version = WAVIN_ZONES_VERSION;
  for (auto &z : b.zones) z.target_c = WAVIN_ZONE_DEFAULT_TARGET_C;
  return b;
}

static void test_compact_roundtrip() {
  std::printf("compact zone blob\n");
  ZonesBlob in = fresh_blob();
  in.zones[0] = {0x0001, 22.5f, 1, "Bad"};
  in.zones[2] = {0x000C, 19.3f, 0, "Living"};   // channels 3+4, switched off
  in.zones[15] = {0x8000, 35.0f, 1, "Last"};
  ZonesCompactBlob c;
  zones_pack(in, c);
  ZonesBlob out;
  zones_unpack(c, out);

  CHECK(out.zones[0].channel_mask == 0x0001 && out.zones[0].enabled == 1, "zone 1 mask/enabled survive");
  CHECK(std::fabs(out.zones[0].target_c - 22.5f) < 0.001f, "zone 1 target survives");
  CHECK(out.zones[2].channel_mask == 0x000C && out.zones[2].enabled == 0, "zone 3 off state survives");
  CHECK(std::fabs(out.zones[2].target_c - 19.3f) < 0.05f, "zone 3 target within 0.05 C");
  CHECK(out.zones[15].channel_mask == 0x8000 && std::fabs(out.zones[15].target_c - 35.0f) < 0.001f, "zone 16 survives");
  CHECK(out.zones[0].name[0] == '\0', "names are not persisted; they stay empty so the Zone (1+2) label is derived");
  CHECK(out.zones[1].channel_mask == 0 && out.zones[1].name[0] == '\0', "empty slot stays empty");
  CHECK(std::fabs(out.zones[1].target_c - 21.0f) < 0.001f, "empty slot keeps the 21 C default");
  CHECK(out.magic == WAVIN_ZONES_MAGIC && out.version == WAVIN_ZONES_VERSION, "unpack sets blob header");

  // Packing what was just unpacked must be byte-identical, or the
  // compare-before-save guard would rewrite flash on every change event.
  ZonesCompactBlob again;
  zones_pack(out, again);
  CHECK(std::memcmp(&c, &again, sizeof(c)) == 0, "pack(unpack(x)) is stable");
}

static void test_compact_edge_cases() {
  std::printf("compact zone blob edge cases\n");
  ZonesBlob in = fresh_blob();
  in.zones[0] = {0x0001, NAN, 1, "nan"};
  in.zones[1] = {0x0002, -5.0f, 1, "neg"};
  in.zones[2] = {0x0004, 99999.0f, 1, "huge"};
  in.zones[3] = {0x0008, 21.0f, 7, "flag"};  // any non-zero enabled byte means on
  ZonesCompactBlob c;
  zones_pack(in, c);
  ZonesBlob out;
  zones_unpack(c, out);
  CHECK(std::fabs(out.zones[0].target_c - 21.0f) < 0.001f, "NaN target falls back to 21 C");
  CHECK(std::fabs(out.zones[1].target_c - 21.0f) < 0.001f, "negative target falls back to 21 C");
  CHECK(out.zones[2].target_c > 0.0f && out.zones[2].target_c < 3300.0f, "huge target is clamped, not wrapped");
  CHECK(out.zones[3].enabled == 1, "enabled is normalised to 0/1");

  // Rebuilding from an all-zero blob must not leave garbage in the unused tail.
  ZonesCompactBlob zero;
  std::memset(&zero, 0, sizeof(zero));
  ZonesBlob z;
  std::memset(&z, 0xAA, sizeof(z));
  zones_unpack(zero, z);
  CHECK(z.zones[5].channel_mask == 0 && z.zones[5].name[0] == '\0' && z.zones[5].name[23] == '\0',
        "unpack clears the whole destination");
}

static void test_strbuf() {
  std::printf("StrBuf matches ostringstream\n");
  const std::string name = "Bad & K\xc3\xb8kken \xe2\x80\x93 x";
  const char *pre = "  # ";
  std::ostringstream a;
  StrBuf b;
  a << "climate:\n" << pre << "- name: \"" << name << "\"\n" << "ch: " << (int) 16 << (int) 0 << (int) -7 << ','
    << (unsigned) 4000000000u << "\n";
  b << "climate:\n" << pre << "- name: \"" << name << "\"\n" << "ch: " << (int) 16 << (int) 0 << (int) -7 << ','
    << (unsigned) 4000000000u << "\n";
  CHECK(a.str() == b.str(), "strings, ints, unsigned and chars format identically");

  // The topology JSON uses fixed-precision floats; compare against the real
  // iostream formatting over the whole plausible range and the rounding edges.
  const float samples[] = {0.0f, 0.05f, 0.15f, 0.25f, 0.35f, 1.005f, 5.0f, 21.0f, 21.45f, 21.5f, 21.55f,
                           22.05f, 35.0f, 90.0f, -5.5f, -0.04f, 99.99f, 1234.5678f};
  bool same = true;
  for (float v : samples) {
    for (int p = 1; p <= 2; p++) {
      std::ostringstream o;
      o << std::fixed << std::setprecision(p) << v;
      StrBuf s;
      s << Fixed{v, p};
      if (o.str() != s.str()) {
        std::printf("  mismatch v=%.6f p=%d: iostream '%s' vs StrBuf '%s'\n", v, p, o.str().c_str(), s.str().c_str());
        same = false;
      }
    }
  }
  CHECK(same, "Fixed{v, n} matches fixed/setprecision for the sample set");
  std::srand(12345);
  bool fuzz = true;
  for (int i = 0; i < 20000 && fuzz; i++) {
    float v = (float) (std::rand() % 20000 - 2000) / 100.0f;
    int p = 1 + std::rand() % 2;
    std::ostringstream o;
    o << std::fixed << std::setprecision(p) << v;
    StrBuf s;
    s << Fixed{v, p};
    fuzz = (o.str() == s.str());
  }
  CHECK(fuzz, "Fixed matches iostream for 20000 random temperatures");
}


int main() {
  std::printf("=== Wavin zone logic tests ===\n");
  test_parse_channel_csv();
  test_mask_to_csv();
  test_offset_setpoint();
  test_should_write_setpoint();
  test_compact_roundtrip();
  test_compact_edge_cases();
  test_strbuf();

  std::printf("==============================\n");
  if (g_failures == 0) {
    std::printf("ALL %d CHECKS PASSED\n", g_checks);
    return 0;
  }
  std::printf("%d of %d CHECKS FAILED\n", g_failures, g_checks);
  return 1;
}
