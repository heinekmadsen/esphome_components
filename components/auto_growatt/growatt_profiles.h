#pragma once

#include <cstddef>
#include <cstdint>

namespace esphome {
namespace auto_growatt {

enum RegType : uint8_t { REG_HOLDING = 0, REG_INPUT = 1 };
enum PointKind : uint8_t { KIND_SENSOR = 0, KIND_NUMBER = 2, KIND_SELECT = 3, KIND_SWITCH = 4, KIND_TIME = 5 };
enum DataType : uint8_t { DT_U16 = 0, DT_I16 = 1, DT_U32 = 2, DT_I32 = 3 };
enum PointFlags : uint16_t { PF_WRITABLE = 1u << 0, PF_DIAGNOSTIC = 1u << 1, PF_DISABLED = 1u << 2 };

struct PointDef {
  const char *key;
  const char *name;
  uint16_t addr;
  uint8_t reg;
  uint8_t kind;
  uint8_t dtype;
  int8_t scale_exp;
  uint16_t flags;
  int16_t min_value;
  int16_t max_value;
  const char *unit;
  const char *options;
  const char *device_class;
  const char *state_class;
};

struct ProfileDef {
  const char *key;
  const char *name;
  const uint16_t *dtcs;
  size_t dtc_count;
  const PointDef *points;
  size_t point_count;
};

const ProfileDef *profile_for_dtc(uint16_t dtc);
const ProfileDef *profile_by_key(const char *key);
const ProfileDef *profile_list(size_t *count);
const char *profile_name(const ProfileDef *profile);
const char *kind_name(uint8_t kind);
const char *dtype_name(uint8_t dtype);

}  // namespace auto_growatt
}  // namespace esphome
