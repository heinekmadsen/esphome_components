// Host-side unit tests for the pure zone logic.
//
//   g++ -std=c++17 -Wall -Werror -I.. -o t test_zone_logic.cpp && ./t
//
// These call the same functions the firmware calls, so a regression here is a
// real regression on-device.

#include "wavin_zone_logic.h"

#include <cstdio>
#include <cmath>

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

// A controller with real valves, and a flash chip that can fail.
struct Rig {
  uint16_t original;       // the polarity it was installed with: 0 = NC, 1 = NO
  uint16_t reg;
  uint16_t colder{0};      // rooms colder than their setpoint
  CoolingState ram{};
  CoolingState flash{};
  int reads{-1};           // how many more reads are answered, -1: all
  int writes{0};
  bool stores{true};
  bool saves{true};

  explicit Rig(uint16_t polarity) : original(polarity), reg(polarity) {}

  // The register inverts the output, and a normally open valve closes when driven.
  bool water_flows(uint8_t ch) const {
    const uint16_t driven = colder ^ reg;
    return ((driven ^ original) >> (ch - 1)) & 1;
  }
  CoolingResult step(uint16_t known, uint16_t in_use) {
    uint16_t current = 0;
    return cooling_step(
        ram, known, in_use, current,
        [this](uint16_t &value) {
          if (reads == 0) return false;
          if (reads > 0) reads--;
          value = reg;
          return true;
        },
        [this](uint16_t value) {
          writes++;
          if (stores) reg = value;
        },
        [this]() {
          if (saves) flash = ram;
          return saves;
        });
  }
  void turn(bool on) {
    ram.phase = on ? CoolingPhase::COOLING : CoolingPhase::RESTORING;
    if (saves) flash = ram;
  }
  void reboot() { ram = flash; }
};

static const uint16_t ALL = 0xFFFF;
static const uint16_t POLARITIES[] = {0x0000, 0xFFFF, 0x0105};  // NC, NO, mixed

static void test_cooling_channels() {
  std::printf("cooling_channels\n");
  CoolingChannels c;
  c.add(1, true, true, false, 23.0f, 10.0f);
  c.add(2, true, true, false, 10.0f, 10.0f);   // closed
  c.add(3, true, true, true, 23.0f, 10.0f);    // off
  c.add(4, true, false, false, 23.0f, 10.0f);  // thermostat lost
  c.add(5, true, true, false, NAN, 10.0f);     // setpoint not read yet
  c.add(6, false, false, false, NAN, 10.0f);   // nothing read yet
  c.add(16, true, true, false, 10.5f, 10.0f);
  CHECK(c.in_use == 0x8001, "only open rooms with a thermostat are reversed");
  CHECK(c.known == (uint16_t) ~0x0030, "a channel that isn't read yet is not decided");
}

static void test_water_flows_when_it_should() {
  std::printf("water flows when it should\n");
  for (uint16_t polarity : POLARITIES) {
    Rig r(polarity);
    r.colder = 0x0005;  // channels 1 and 3 are cold, 2 and 9 are warm
    const uint16_t in_use = 0x0003;  // 3 and 9 are closed rooms

    CHECK(r.water_flows(1) && !r.water_flows(2), "heating: cold rooms only");
    r.turn(true);
    CHECK(r.step(ALL, in_use) == CoolingResult::WRITTEN, "cooling is written");
    CHECK(!r.water_flows(1) && r.water_flows(2), "cooling: warm rooms only");
    CHECK(!r.water_flows(9), "a closed room stays closed, however warm");
    for (uint8_t ch = 1; ch <= 2; ch++)
      CHECK(valve_open((r.colder >> (ch - 1)) & 1, true) == r.water_flows(ch), "the climates show the same");
    r.turn(false);
    r.step(ALL, 0);
    CHECK(r.reg == polarity && r.water_flows(1) && !r.water_flows(2), "heating again, as installed");
  }
}

static void test_cooling_failures() {
  std::printf("cooling failures\n");
  Rig unsaved(0x0100);
  unsaved.turn(true);
  unsaved.saves = false;
  CHECK(unsaved.step(ALL, 0x0001) == CoolingResult::NOT_SAVED && unsaved.writes == 0,
        "nothing is reversed unless the original is saved");

  Rig silent(0x0000);
  silent.turn(true);
  silent.reads = 0;
  CHECK(silent.step(ALL, 0x0001) == CoolingResult::NOT_READ && silent.writes == 0, "a silent bus gets no write");

  Rig stubborn(0x0000);
  stubborn.turn(true);
  stubborn.stores = false;
  CHECK(stubborn.step(ALL, 0x0001) == CoolingResult::NOT_CONFIRMED, "a write that isn't stored is noticed");

  Rig idle(0x0000);
  idle.turn(true);
  for (int i = 0; i < 1440; i++) idle.step(ALL, 0x0001);
  CHECK(idle.writes == 1, "a day of cooling is one write");

  Rig booting(0x0000);
  booting.turn(true);
  booting.step(ALL, 0x0031);
  booting.reboot();
  booting.step((uint16_t) ~0x0031, 0);
  CHECK(booting.reg == 0x0031, "after a reboot, channels that aren't read yet keep cooling");
  booting.step(ALL, 0x0030);
  CHECK(booting.reg == 0x0030, "and are decided once they are");

  Rig shared(0x0000);
  shared.turn(true);
  shared.step(ALL, 0x0003);
  shared.reg ^= 0x8000;  // changed by something else
  shared.turn(false);
  shared.step(ALL, 0);
  CHECK(shared.reg == 0x8000, "only the channels it reversed are put back");
}

// Reboots, controller power cuts, lost answers and failed saves in any order:
// the original polarity must always come back.
static void test_cooling_always_comes_back() {
  std::printf("cooling always comes back\n");
  uint32_t seed = 1;
  auto random = [&seed](uint32_t n) { return (seed = seed * 1103515245u + 12345u) / 65536u % n; };
  int lost = 0, unsafe = 0, never_cooled = 0;
  for (int run = 0; run < 3000; run++) {
    Rig r(POLARITIES[run % 3]);
    bool cooled = false;
    for (int i = 0; i < 30; i++) {
      r.saves = random(5) != 0;
      r.stores = random(5) != 0;
      r.reads = random(4) ? -1 : (int) random(2);
      switch (random(6)) {
        case 0: r.turn(random(3) != 0); break;
        case 1: r.reboot(); break;
        case 2: r.reg = r.original; break;  // the controller lost its setting
        default:
          if (r.ram.phase != CoolingPhase::IDLE) r.step((uint16_t) random(65536), (uint16_t) random(65536));
      }
      cooled |= r.reg != r.original;
      // Whatever happens next, a reboot must still know how to undo this.
      const uint16_t changed = r.reg ^ r.original;
      if (changed && (!r.flash.baseline_valid || r.flash.baseline != r.original || (changed & ~r.flash.owned))) unsafe++;
    }
    r.saves = r.stores = true;
    r.reads = -1;
    r.reboot();
    r.turn(false);
    r.step(ALL, 0);
    if (r.reg != r.original || r.ram.phase != CoolingPhase::IDLE) lost++;
    if (!cooled) never_cooled++;
  }
  CHECK(unsafe == 0, "the flash can undo every change at any moment");
  CHECK(lost == 0, "the original polarity comes back");
  CHECK(never_cooled < 300, "the runs really reversed something");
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

int main() {
  std::printf("=== Wavin zone logic tests ===\n");
  test_parse_channel_csv();
  test_mask_to_csv();
  test_cooling_channels();
  test_water_flows_when_it_should();
  test_cooling_failures();
  test_cooling_always_comes_back();
  test_offset_setpoint();
  test_should_write_setpoint();

  std::printf("==============================\n");
  if (g_failures == 0) {
    std::printf("ALL %d CHECKS PASSED\n", g_checks);
    return 0;
  }
  std::printf("%d of %d CHECKS FAILED\n", g_failures, g_checks);
  return 1;
}
