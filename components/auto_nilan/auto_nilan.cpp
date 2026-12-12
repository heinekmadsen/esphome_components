#include "auto_nilan.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "esphome/core/defines.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#ifdef USE_API
#include "esphome/components/api/api_server.h"
#endif

namespace esphome {
namespace auto_nilan {

static const char *const TAG = "auto_nilan";

static const char *const UNIT_TEMP = "\xC2\xB0" "C";

// ESPHome's API TCP backlog is small (roughly 16 KB with the default queue),
// and the initial entity sync can already have data queued when the topology
// state is published. Keep each topology chunk small enough to fit.
static constexpr size_t TEXT_STATE_CHUNK_SIZE = 2048;
// One chunk per loop pass is not enough: ESPHome deduplicates multiple updates
// of the same entity inside one API batch. Space chunks beyond the default
// 100 ms batch delay so each one is sent as its own state update.
static constexpr uint32_t TEXT_STATE_CHUNK_INTERVAL_MS = 300;
static constexpr uint32_t STALE_AFTER_MS = 300000;

static void json_escape(std::string &out, const char *text) {
  if (text == nullptr)
    return;
  for (const char *p = text; *p != '\0'; p++) {
    switch (*p) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if ((uint8_t) *p < 0x20) {
          char buf[8];
          snprintf(buf, sizeof(buf), "\\u%04x", (unsigned) (uint8_t) *p);
          out += buf;
        } else {
          out += *p;
        }
        break;
    }
  }
}

static void append_options(std::string &out, const char *options) {
  if (options == nullptr || options[0] == '\0') {
    out += "null";
    return;
  }
  out += '[';
  const char *start = options;
  bool first = true;
  while (true) {
    const char *bar = strchr(start, '|');
    const size_t len = bar == nullptr ? strlen(start) : (size_t) (bar - start);
    if (!first)
      out += ',';
    out += '"';
    std::string part(start, len);
    json_escape(out, part.c_str());
    out += '"';
    first = false;
    if (bar == nullptr)
      break;
    start = bar + 1;
  }
  out += ']';
}

static void append_value(std::string &out, float value, int8_t scale) {
  if (std::isnan(value)) {
    out += "null";
    return;
  }
  char buf[32];
  if (scale <= -2) {
    snprintf(buf, sizeof(buf), "%.2f", value);
  } else if (scale == -1) {
    snprintf(buf, sizeof(buf), "%.1f", value);
  } else {
    snprintf(buf, sizeof(buf), "%.0f", value);
  }
  out += buf;
}

static uint8_t option_count(const char *options) {
  if (options == nullptr || options[0] == '\0')
    return 0;
  uint8_t count = 1;
  for (const char *p = options; *p != '\0'; p++) {
    if (*p == '|')
      count++;
  }
  return count;
}

static void append_caps(std::string &out, uint16_t caps) {
  out += '[';
  bool first = true;
  for (uint8_t bit = 0; bit < 12; bit++) {
    const uint16_t cap = (uint16_t) (1u << bit);
    if ((caps & cap) == 0)
      continue;
    const char *name = cap_name(cap);
    if (name == nullptr || name[0] == '\0')
      continue;
    if (!first)
      out += ',';
    out += '"';
    out += name;
    out += '"';
    first = false;
  }
  out += ']';
}

void AutoNilan::setup() {
  modbus_setup_gpio(this->flow_control_pin_);

  uint32_t baud = 19200;
  if (this->parent_ != nullptr) {
    const uint32_t parent_baud = this->parent_->get_baud_rate();
    if (parent_baud != 0)
      baud = parent_baud;
  }
  modbus_compute_timing(baud, this->timing_);

  ESP_LOGCONFIG(TAG,
                "Nilan auto-detect hub (addr=%u baud=%u pre=%uus post=%uus inter=%uus gap=%uus timeout=%ums "
                "flow_control=%s)",
                (unsigned) this->address_, (unsigned) baud, (unsigned) this->timing_.pre_tx_us,
                (unsigned) this->timing_.post_tx_us, (unsigned) this->timing_.inter_frame_us,
                (unsigned) this->timing_.rx_gap_us, (unsigned) this->timing_.rx_timeout_ms,
                this->flow_control_pin_ != nullptr ? "external pin" : "uart bus");
}

void AutoNilan::dump_config() {
  ESP_LOGCONFIG(TAG, "Nilan auto-detect:");
  ESP_LOGCONFIG(TAG, "  Address: %u", (unsigned) this->address_);
  ESP_LOGCONFIG(TAG, "  Profile: %s", profile_name(this->profile_));
  ESP_LOGCONFIG(TAG, "  Model: %u (%s)", (unsigned) this->model_, model_name(this->model_));
  ESP_LOGCONFIG(TAG, "  Commissioned: %s", this->commissioned_ ? "yes" : "no");
  ESP_LOGCONFIG(TAG, "  Points: %u", (unsigned) this->points_.size());
  ESP_LOGCONFIG(TAG, "  Receive timeout: %ums", (unsigned) this->timing_.rx_timeout_ms);
}

void AutoNilan::set_error_(const std::string &error) {
  if (this->last_error_ != error) {
    this->last_error_ = error;
    if (!error.empty())
      ESP_LOGW(TAG, "%s", error.c_str());
  }
}

void AutoNilan::add_probe_(const char *name, bool ok, uint16_t value) {
  if (this->probe_json_.size() > 1)
    this->probe_json_ += ',';
  this->probe_json_ += '"';
  this->probe_json_ += name;
  this->probe_json_ += "\":";
  if (ok)
    this->probe_json_ += std::to_string(value);
  else
    this->probe_json_ += "null";
}

bool AutoNilan::read_raw_(uint8_t reg_type, uint16_t address, uint16_t &value) {
  std::vector<uint16_t> out;
  const uint8_t fc = reg_type == REG_HOLDING ? 0x03 : 0x04;
  if (!modbus_read_registers(*this, this->flow_control_pin_, this->address_, fc, address, 1, out, this->timing_,
                             this->stats_))
    return false;
  if (out.empty())
    return false;
  value = out[0];
  return true;
}

bool AutoNilan::read_block_(uint8_t reg_type, uint16_t address, uint16_t count, std::vector<uint16_t> &out) {
  const uint8_t fc = reg_type == REG_HOLDING ? 0x03 : 0x04;
  return modbus_read_registers(*this, this->flow_control_pin_, this->address_, fc, address, count, out, this->timing_,
                               this->stats_);
}

bool AutoNilan::write_raw_(uint16_t address, uint16_t value) {
  if (this->profile_ == PROFILE_CTS602)
    return modbus_write_registers(*this, this->flow_control_pin_, this->address_, address, &value, 1,
                                  this->timing_, this->stats_);
  return modbus_write_register(*this, this->flow_control_pin_, this->address_, address, value, this->timing_,
                               this->stats_);
}

bool AutoNilan::detect_profile_() {
  uint16_t bus_version = 0;
  uint16_t model = 0;
  bool bus_ok = this->read_raw_(REG_INPUT, 0, bus_version);
  bool model_ok = this->read_raw_(REG_HOLDING, 1000, model);
  // A single noisy identity read must not send a CTS602 down the CTS400 path.
  if (!bus_ok)
    bus_ok = this->read_raw_(REG_INPUT, 0, bus_version);
  if (!model_ok)
    model_ok = this->read_raw_(REG_HOLDING, 1000, model);

  if (bus_ok && model_ok && bus_version > 0 && bus_version < 200 && model > 0 && model <= 40) {
    this->profile_ = PROFILE_CTS602;
    this->model_ = model;
    this->bus_version_ = bus_version;
    this->caps_ = caps_from_model(model);
    return true;
  }

  uint16_t extract_air = 0;
  uint16_t room_setpoint = 0;
  const bool extract_ok = this->read_raw_(REG_INPUT, 24, extract_air);
  const bool room_ok = this->read_raw_(REG_HOLDING, 37, room_setpoint);
  if (extract_ok && room_ok && extract_air <= 1000 && room_setpoint <= 400) {
    this->profile_ = PROFILE_CTS400;
    this->model_ = 0;
    this->caps_ = CAP_HEATING | CAP_RH;
    return true;
  }
  return false;
}

AutoNilan::ProbeResult AutoNilan::probe_hot_water_() {
  uint16_t value = 0;
  bool any_present = false;
  bool any_unknown = false;
  bool any_absent = false;
  bool explicit_zero = false;
  bool supported = false;

  auto probe = [&](uint8_t reg, uint16_t address, const char *name) {
    const bool ok = this->read_raw_(reg, address, value);
    this->add_probe_(name, ok, value);
    if (ok)
      any_present = true;
    else if (this->stats_.last_exception == 0x02)
      any_absent = true;
    else
      any_unknown = true;
    return ok;
  };

  if (probe(REG_INPUT, 1700, "ir1700")) {
    if (value >= 1 && value <= 3)
      supported = true;
    else if (value == 0)
      explicit_zero = true;
  }

  if (probe(REG_INPUT, 211, "ir211")) {
    const float temp = (float) (int16_t) value * 0.01f;
    if (temp > -10.0f && temp < 120.0f)
      supported = true;
  }
  if (probe(REG_INPUT, 212, "ir212")) {
    const float temp = (float) (int16_t) value * 0.01f;
    if (temp > -10.0f && temp < 120.0f)
      supported = true;
  }
  if (probe(REG_HOLDING, 1700, "hr1700") && value >= 500 && value <= 8000)
    supported = true;
  if (probe(REG_HOLDING, 1701, "hr1701") && value >= 500 && value <= 8000)
    supported = true;

  if (supported || model_likely_has_hot_water(this->model_))
    return ProbeResult::SUPPORTED;
  if (any_unknown)
    return ProbeResult::UNKNOWN;
  if (explicit_zero || any_absent)
    return ProbeResult::UNSUPPORTED;
  return ProbeResult::UNKNOWN;
}

AutoNilan::ProbeResult AutoNilan::probe_central_heat_() {
  uint16_t value = 0;
  bool setpoint = false;
  bool return_ok = false;
  bool supply_ok = false;
  bool any_unknown = false;

  auto probe = [&](uint8_t reg, uint16_t address, const char *name) {
    const bool ok = this->read_raw_(reg, address, value);
    this->add_probe_(name, ok, value);
    if (!ok && this->stats_.last_exception != 0x02)
      any_unknown = true;
    return ok;
  };

  if (probe(REG_INPUT, 1800, "ir1800")) {
    const float temp = (float) (int16_t) value * 0.01f;
    if (temp > 0.0f && temp < 120.0f)
      setpoint = true;
  }
  if (probe(REG_INPUT, 213, "ir213")) {
    const float temp = (float) (int16_t) value * 0.01f;
    if (temp > 0.0f && temp < 120.0f)
      return_ok = true;
  }
  if (probe(REG_INPUT, 214, "ir214")) {
    const float temp = (float) (int16_t) value * 0.01f;
    if (temp > 0.0f && temp < 120.0f)
      supply_ok = true;
  }

  if (setpoint && return_ok && supply_ok)
    return ProbeResult::SUPPORTED;
  if (any_unknown)
    return ProbeResult::UNKNOWN;
  return ProbeResult::UNSUPPORTED;
}

void AutoNilan::probe_capabilities_() {
  uint16_t value = 0;
  this->caps_unknown_ = 0;
  this->probe_json_ = "{";
  if (this->profile_ == PROFILE_CTS602) {
    if (this->read_raw_(REG_INPUT, 3003, value) && value == 1)
      this->caps_ |= CAP_CO2;
    if (this->read_raw_(REG_HOLDING, 4108, value) && value >= 1)
      this->caps_ |= CAP_RH;
    if (this->read_raw_(REG_INPUT, 1500, value) && value > 0)
      this->caps_ |= CAP_COMPRESSOR;
    if (model_has_cooling(this->model_))
      this->caps_ |= CAP_COMPRESSOR;
    if (this->read_raw_(REG_INPUT, 3000, value) && value <= 1)
      this->caps_ |= CAP_BYPASS;
    if (this->read_raw_(REG_INPUT, 2100, value) && value != 0xFFFF && value != 0x8000)
      this->caps_ |= CAP_PREHEAT;
    if (this->read_raw_(REG_INPUT, 3101, value) && value == 12)
      this->caps_ |= CAP_EXPANSION;
    if (this->read_raw_(REG_INPUT, 2200, value) && value <= 1)
      this->caps_ |= CAP_PRESSURE;

    const ProbeResult hot_water = this->probe_hot_water_();
    if (hot_water == ProbeResult::SUPPORTED)
      this->caps_ |= CAP_HOT_WATER;
    else if (hot_water == ProbeResult::UNKNOWN)
      this->caps_unknown_ |= CAP_HOT_WATER;

    if (this->probe_central_heat_() == ProbeResult::SUPPORTED)
      this->caps_ |= CAP_CENTRAL_HEAT;
  } else if (this->profile_ == PROFILE_CTS400) {
    this->caps_ = CAP_RH;
    if (this->read_raw_(REG_HOLDING, 48, value)) {
      if (value == 1)
        this->caps_ |= CAP_VOC;
      else if (value == 2)
        this->caps_ |= CAP_CO2;
    }
    if (this->read_raw_(REG_INPUT, 23, value))
      this->caps_ |= CAP_BYPASS;
    if (this->read_raw_(REG_HOLDING, 57, value))
      this->caps_ |= CAP_HEATING;
  }
  this->probe_json_ += "}";
}

void AutoNilan::build_point_list_() {
  this->points_.clear();
  const PointDef *defs = catalog_points(this->profile_);
  const size_t count = catalog_size(this->profile_);
  this->points_.reserve(count);
  for (size_t i = 0; i < count; i++) {
    const PointDef &def = defs[i];
    if (def.req_cap != 0 && (this->caps_ & def.req_cap) == 0) {
      // An unconfirmed feature may still expose safe read-only diagnostics.
      // Writable controls require positive confirmation.
      if ((this->caps_unknown_ & def.req_cap) == 0 || (def.flags & PF_WRITABLE) != 0)
        continue;
    }
    RuntimePoint point;
    point.def = &def;
    point.present = true;
    this->points_.push_back(point);
  }
}

void AutoNilan::probe_optional_points_() {
  std::vector<size_t> order;
  order.reserve(this->points_.size());
  for (size_t i = 0; i < this->points_.size(); i++) {
    if ((this->points_[i].def->flags & PF_OPTIONAL) != 0)
      order.push_back(i);
  }
  std::sort(order.begin(), order.end(), [this](size_t a, size_t b) {
    const PointDef *pa = this->points_[a].def;
    const PointDef *pb = this->points_[b].def;
    if (pa->reg != pb->reg)
      return pa->reg < pb->reg;
    return pa->addr < pb->addr;
  });

  for (size_t i = 0; i < order.size();) {
    const PointDef *first = this->points_[order[i]].def;
    const uint8_t reg = first->reg;
    const uint16_t start = first->addr;
    size_t last = i;
    uint16_t count = 1;
    while (last + 1 < order.size() && count < 16) {
      const PointDef *a = this->points_[order[last]].def;
      const PointDef *b = this->points_[order[last + 1]].def;
      if (b->reg != reg || b->addr != (uint16_t) (a->addr + 1))
        break;
      last++;
      count++;
    }

    std::vector<uint16_t> raw;
    const bool block_ok = this->read_block_(reg, start, count, raw) && raw.size() >= count;
    if (!block_ok) {
      ESP_LOGD(TAG, "Optional block failed reg=%s addr=%u count=%u, probing individually",
               reg == REG_HOLDING ? "holding" : "input", (unsigned) start, (unsigned) count);
    }

    for (size_t k = i; k <= last; k++) {
      RuntimePoint &point = this->points_[order[k]];
      uint16_t value = 0xFFFF;
      bool ok = false;
      if (block_ok) {
        value = raw[(size_t) (point.def->addr - start)];
        ok = true;
      } else {
        std::vector<uint16_t> single;
        ok = this->read_block_(reg, point.def->addr, 1, single) && single.size() >= 1;
        if (ok)
          value = single[0];
      }

      if (!ok) {
        if (this->stats_.last_exception == 0x02) {
          ESP_LOGW(TAG, "Optional point '%s' (%s %u) reports illegal address, removing", point.def->key,
                   reg == REG_HOLDING ? "HR" : "IR", (unsigned) point.def->addr);
          point.present = false;
          this->topology_dirty_ = true;
        } else {
          // A timeout/CRC error is not proof that the feature is absent.
          point.fresh = false;
        }
        continue;
      }
      if (value == 0xFFFF || value == 0x8000) {
        point.present = false;
        this->topology_dirty_ = true;
        continue;
      }
      point.value = decode_(*point.def, value);
      point.fresh = true;
      point.last_ok_ms = millis();
      point.present = plausible_(*point.def, point.value);
      if (!point.present)
        this->topology_dirty_ = true;
    }
    i = last + 1;
  }
}

bool AutoNilan::poll_once_() {
  std::vector<size_t> order;
  order.reserve(this->points_.size());
  for (size_t i = 0; i < this->points_.size(); i++) {
    const RuntimePoint &point = this->points_[i];
    if (!point.present || point.def->kind == KIND_BUTTON)
      continue;
    order.push_back(i);
  }
  std::sort(order.begin(), order.end(), [this](size_t a, size_t b) {
    const PointDef *pa = this->points_[a].def;
    const PointDef *pb = this->points_[b].def;
    if (pa->reg != pb->reg)
      return pa->reg < pb->reg;
    return pa->addr < pb->addr;
  });

  bool any_ok = false;
  for (size_t i = 0; i < order.size();) {
    const PointDef *first = this->points_[order[i]].def;
    const uint8_t reg = first->reg;
    const uint16_t start = first->addr;
    size_t last = i;
    uint16_t count = 1;
    while (last + 1 < order.size() && count < 16) {
      const PointDef *a = this->points_[order[last]].def;
      const PointDef *b = this->points_[order[last + 1]].def;
      if (b->reg != reg || b->addr != (uint16_t) (a->addr + 1))
        break;
      last++;
      count++;
    }

    for (size_t k = i; k <= last; k++)
      this->points_[order[k]].fresh = false;

    std::vector<uint16_t> raw;
    if (this->read_block_(reg, start, count, raw) && raw.size() >= count) {
      any_ok = true;
      for (size_t k = i; k <= last; k++) {
        RuntimePoint &point = this->points_[order[k]];
        const uint16_t raw_value = raw[(size_t) (point.def->addr - start)];
        if (raw_value == 0xFFFF || raw_value == 0x8000) {
          point.value = NAN;
          point.fresh = false;
          point.present = false;
          this->topology_dirty_ = true;
          continue;
        }
        point.value = decode_(*point.def, raw_value);
        point.fresh = true;
        point.last_ok_ms = millis();
      }
    } else if (count > 1) {
      // Some controllers reject a whole block when a single register in it is
      // not implemented. Read the registers individually so the ones that do
      // exist keep their values; a hard "illegal data address" means the point
      // is not present on this model, so drop it from the topology.
      ESP_LOGD(TAG, "Poll block failed reg=%s addr=%u count=%u, splitting",
               reg == REG_HOLDING ? "holding" : "input", (unsigned) start, (unsigned) count);
      for (size_t k = i; k <= last; k++) {
        RuntimePoint &point = this->points_[order[k]];
        std::vector<uint16_t> single;
        if (this->read_block_(reg, point.def->addr, 1, single) && single.size() >= 1) {
          if (single[0] == 0xFFFF || single[0] == 0x8000) {
            point.value = NAN;
            point.fresh = false;
            point.present = false;
            this->topology_dirty_ = true;
            continue;
          }
          any_ok = true;
          point.value = decode_(*point.def, single[0]);
          point.fresh = true;
          point.last_ok_ms = millis();
        } else if (this->stats_.last_exception == 0x02) {
          ESP_LOGW(TAG, "Point '%s' (%s %u) reports illegal address, removing", point.def->key,
                   reg == REG_HOLDING ? "HR" : "IR", (unsigned) point.def->addr);
          point.present = false;
          this->topology_dirty_ = true;
        }
      }
    } else {
      ESP_LOGD(TAG, "Poll block failed reg=%s addr=%u count=%u", reg == REG_HOLDING ? "holding" : "input",
               (unsigned) start, (unsigned) count);
      if (this->stats_.last_exception == 0x02) {
        ESP_LOGW(TAG, "Point '%s' (%s %u) reports illegal address, removing", this->points_[order[i]].def->key,
                 reg == REG_HOLDING ? "HR" : "IR", (unsigned) start);
        this->points_[order[i]].present = false;
        this->topology_dirty_ = true;
      }
    }
    i = last + 1;
  }

  this->online_ = any_ok;
  if (any_ok) {
    this->last_success_ms_ = millis();
    this->last_error_.clear();
  } else if (this->commissioned_) {
    this->set_error_("all Modbus reads failed");
  } else {
    this->set_error_("controller not responding");
  }
  this->poll_count_++;
  return any_ok;
}

void AutoNilan::commission() {
  this->commission_attempts_++;
  this->last_commission_attempt_ms_ = millis();
  this->profile_ = PROFILE_UNKNOWN;
  this->model_ = 0;
  this->bus_version_ = 0;
  this->caps_ = 0;
  this->caps_unknown_ = 0;
  this->probe_json_ = "{}";
  this->commissioned_ = false;
  this->points_.clear();
  this->topology_json_.clear();

  ESP_LOGI(TAG, "Commissioning (attempt %u)", (unsigned) this->commission_attempts_);
  if (!this->detect_profile_()) {
    this->set_error_("no Nilan controller detected");
    this->build_status_(this->status_json_);
    if (this->status_sensor_ != nullptr)
      this->status_sensor_->publish_state(this->status_json_);
    return;
  }

  this->probe_capabilities_();
  this->build_point_list_();
  this->probe_optional_points_();
  this->commissioned_ = true;
  this->last_error_.clear();

  ESP_LOGI(TAG, "Detected %s, model %u (%s), caps 0x%04X, %u points", profile_name(this->profile_),
           (unsigned) this->model_, model_name(this->model_), (unsigned) this->caps_,
           (unsigned) this->points_.size());

  this->build_topology_(this->points_, this->profile_, this->model_, this->caps_, this->topology_json_);
  this->topology_dirty_ = true;
  this->poll_once_();
  this->publish_payloads_();
}

void AutoNilan::request_topology() {
  if (!this->commissioned_)
    return;
  if (this->topology_json_.empty())
    this->build_topology_(this->points_, this->profile_, this->model_, this->caps_, this->topology_json_);
  if (this->topology_sensor_ == nullptr || this->topology_json_.empty())
    return;

  if (this->topology_json_.size() <= TEXT_STATE_CHUNK_SIZE) {
    this->topology_publish_active_ = false;
    this->topology_sensor_->publish_state(this->topology_json_);
    return;
  }

  size_t parts = 0;
  for (size_t offset = 0; offset < this->topology_json_.size(); parts++) {
    size_t end = std::min(offset + TEXT_STATE_CHUNK_SIZE, this->topology_json_.size());
    while (end < this->topology_json_.size() &&
           ((uint8_t) this->topology_json_[end] & 0xC0) == 0x80)
      end--;
    offset = end;
  }
  this->topology_publish_parts_ = parts;
  ESP_LOGD(TAG, "Publishing %u-byte topology in %u chunks", (unsigned) this->topology_json_.size(),
           (unsigned) this->topology_publish_parts_);
  this->topology_publish_part_ = 0;
  this->topology_publish_offset_ = 0;
  this->topology_publish_active_ = true;
  this->topology_publish_next_ms_ = millis();
}

void AutoNilan::loop() {
  PollingComponent::loop();

#ifdef USE_API
  bool has_api_client = false;
  if (api::global_api_server != nullptr) {
    auto clients = api::global_api_server->active_clients();
    has_api_client = clients.begin() != clients.end();
  }
  if (!has_api_client) {
    this->api_client_seen_ = false;
    this->api_client_requested_ = false;
  } else {
    if (!this->api_client_seen_) {
      this->api_client_seen_ = true;
      this->api_client_requested_ = false;
      this->api_client_seen_ms_ = millis();
    }
    // Let the client finish subscribing to states before publishing chunks.
    if (!this->api_client_requested_ &&
        (uint32_t) (millis() - this->api_client_seen_ms_) >= 1000) {
      this->api_client_requested_ = true;
      this->request_topology();
    }
  }
#endif

  if (!this->topology_publish_active_)
    return;
  if ((int32_t) (millis() - this->topology_publish_next_ms_) < 0)
    return;
  this->publish_topology_chunk_();
}

void AutoNilan::update() {
  const uint32_t start = millis();
  if (!this->commissioned_) {
    const bool due = this->commission_attempts_ == 0 ||
                     (uint32_t) (millis() - this->last_commission_attempt_ms_) >= 60000;
    if (due) {
      this->commission();
    } else {
      this->build_status_(this->status_json_);
      if (this->status_sensor_ != nullptr)
        this->status_sensor_->publish_state(this->status_json_);
    }
    this->poll_duration_ms_ = millis() - start;
    return;
  }

  this->last_poll_ms_ = millis();
  this->poll_once_();
  this->poll_duration_ms_ = millis() - start;
  this->publish_payloads_();
}

void AutoNilan::publish_topology_chunk_() {
  if (!this->topology_publish_active_ || this->topology_sensor_ == nullptr ||
      this->topology_publish_part_ >= this->topology_publish_parts_) {
    this->topology_publish_active_ = false;
    return;
  }

  const size_t part = this->topology_publish_part_;
  const size_t start = this->topology_publish_offset_;
  size_t end = std::min(start + TEXT_STATE_CHUNK_SIZE, this->topology_json_.size());
  // Do not split a UTF-8 sequence (the topology contains degree signs).
  while (end < this->topology_json_.size() &&
         ((uint8_t) this->topology_json_[end] & 0xC0) == 0x80)
    end--;
  const size_t len = end - start;
  std::string chunk(this->topology_json_.data() + start, len);

  std::string state;
  state.reserve(len + 64);
  state += "{\"part\":";
  state += std::to_string(part);
  state += ",\"parts\":";
  state += std::to_string(this->topology_publish_parts_);
  state += ",\"data\":\"";
  json_escape(state, chunk.c_str());
  state += "\"}";
  this->topology_sensor_->publish_state(state);

  this->topology_publish_offset_ = end;
  this->topology_publish_part_++;
  if (this->topology_publish_part_ >= this->topology_publish_parts_) {
    this->topology_publish_active_ = false;
  } else {
    uint32_t interval = TEXT_STATE_CHUNK_INTERVAL_MS;
#ifdef USE_API
    if (api::global_api_server != nullptr)
      interval = std::max<uint32_t>(interval, (uint32_t) api::global_api_server->get_batch_delay() + 100);
#endif
    this->topology_publish_next_ms_ = millis() + interval;
  }
}

void AutoNilan::publish_payloads_() {
  this->build_values_(this->values_json_);
  this->build_status_(this->status_json_);
  if (this->topology_dirty_ && this->commissioned_) {
    this->build_topology_(this->points_, this->profile_, this->model_, this->caps_, this->topology_json_);
    this->request_topology();
    this->topology_dirty_ = false;
  }
  if (this->values_sensor_ != nullptr)
    this->values_sensor_->publish_state(this->values_json_);
  if (this->status_sensor_ != nullptr)
    this->status_sensor_->publish_state(this->status_json_);
}

AutoNilan::RuntimePoint *AutoNilan::find_point_(const std::string &key) {
  for (auto &point : this->points_) {
    if (key == point.def->key)
      return &point;
  }
  return nullptr;
}

float AutoNilan::decode_(const PointDef &def, uint16_t raw) {
  int32_t value = raw;
  if ((def.flags & PF_SIGNED) != 0)
    value = (int16_t) raw;
  return (float) value * powf(10.0f, (float) def.scale_exp);
}

uint16_t AutoNilan::encode_(const PointDef &def, float human) {
  const double scaled = (double) human / pow(10.0, (double) def.scale_exp);
  int32_t raw = (int32_t) lround(scaled);
  if ((def.flags & PF_SIGNED) != 0) {
    if (raw < -32768)
      raw = -32768;
    if (raw > 32767)
      raw = 32767;
    return (uint16_t) (int16_t) raw;
  }
  if (raw < 0)
    raw = 0;
  if (raw > 65535)
    raw = 65535;
  return (uint16_t) raw;
}

bool AutoNilan::plausible_(const PointDef &def, float human) {
  if (std::isnan(human))
    return false;
  if (def.kind == KIND_BINARY)
    return human == 0.0f || human == 1.0f;
  if (def.kind != KIND_SENSOR && def.kind != KIND_NUMBER)
    return true;
  if (def.unit != nullptr && strcmp(def.unit, UNIT_TEMP) == 0)
    return human > -60.0f && human < 150.0f;
  if (def.unit != nullptr && strcmp(def.unit, "%") == 0)
    return human > -1.0f && human < 101.0f;
  if (def.unit != nullptr && strcmp(def.unit, "ppm") == 0)
    return human >= 0.0f && human < 10000.0f;
  return human > -100000.0f && human < 100000.0f;
}

void AutoNilan::build_topology_(const std::vector<RuntimePoint> &points, Profile profile, uint16_t model,
                                uint16_t caps, std::string &out) {
  out.clear();
  out.reserve(16384);
  out += "{\"version\":1,\"profile\":\"";
  out += profile_name(profile);
  out += "\",\"model\":";
  out += std::to_string(model);
  out += ",\"model_name\":\"";
  json_escape(out, model_name(model));
  out += "\",\"caps\":";
  append_caps(out, caps);
  out += ",\"points\":[";

  bool first = true;
  for (const auto &point : points) {
    if (!point.present)
      continue;
    const PointDef &def = *point.def;
    if (!first)
      out += ',';
    first = false;

    out += "{\"key\":\"";
    json_escape(out, def.key);
    out += "\",\"name\":\"";
    json_escape(out, def.name);
    out += "\",\"kind\":\"";
    out += kind_name(def.kind);
    out += "\",\"reg\":\"";
    out += def.reg == REG_HOLDING ? "holding" : "input";
    out += "\",\"addr\":";
    out += std::to_string(def.addr);
    out += ",\"scale\":";
    out += std::to_string((int) def.scale_exp);
    out += ",\"signed\":";
    out += (def.flags & PF_SIGNED) != 0 ? "true" : "false";

    if (def.kind == KIND_SENSOR || def.kind == KIND_BINARY) {
      out += ",\"min\":null,\"max\":null";
    } else {
      out += ",\"min\":";
      out += std::to_string((int) def.min_value);
      out += ",\"max\":";
      out += std::to_string((int) def.max_value);
    }

    out += ",\"unit\":";
    if (def.unit == nullptr || def.unit[0] == '\0') {
      out += "null";
    } else {
      out += '"';
      json_escape(out, def.unit);
      out += '"';
    }
    out += ",\"options\":";
    append_options(out, def.options);
    out += ",\"writable\":";
    out += (def.flags & PF_WRITABLE) != 0 ? "true" : "false";
    out += ",\"diagnostic\":";
    out += (def.flags & PF_DIAG) != 0 ? "true" : "false";
    out += ",\"disabled\":";
    out += (def.flags & PF_DISABLED) != 0 ? "true" : "false";
    out += ",\"cap\":";
    const char *cap = def.req_cap != 0 ? cap_name(def.req_cap) : "";
    if (cap == nullptr || cap[0] == '\0') {
      out += "null";
    } else {
      out += '"';
      out += cap;
      out += '"';
    }
    out += '}';
  }
  out += "]}";
}

void AutoNilan::build_values_(std::string &out) {
  out.clear();
  out.reserve(8192);
  out += "{\"ts\":";
  out += std::to_string(millis() / 1000);
  out += ",\"online\":";
  out += this->online_ ? "true" : "false";
  out += ",\"profile\":\"";
  out += profile_name(this->profile_);
  out += "\",\"values\":{";
  bool first = true;
  for (const auto &point : this->points_) {
    if (!point.present || std::isnan(point.value))
      continue;
    if (!point.fresh && point.last_ok_ms != 0 && (uint32_t) (millis() - point.last_ok_ms) > STALE_AFTER_MS)
      continue;
    if (!first)
      out += ',';
    first = false;
    out += '"';
    out += point.def->key;
    out += "\":";
    append_value(out, point.value, point.def->scale_exp);
  }
  out += "}}";
}

void AutoNilan::build_status_(std::string &out) {
  out.clear();
  out.reserve(1024);
  out += "{\"online\":";
  out += this->online_ ? "true" : "false";
  out += ",\"commissioned\":";
  out += this->commissioned_ ? "true" : "false";
  out += ",\"profile\":\"";
  out += profile_name(this->profile_);
  out += "\",\"model\":";
  out += std::to_string(this->model_);
  out += ",\"model_name\":\"";
  json_escape(out, model_name(this->model_));
  out += "\",\"bus_version\":";
  out += std::to_string(this->bus_version_);
  out += ",\"caps\":";
  append_caps(out, this->caps_);
  out += ",\"caps_unknown\":";
  append_caps(out, this->caps_unknown_);
  out += ",\"probes\":";
  out += this->probe_json_.empty() ? "{}" : this->probe_json_;
  out += ",\"points\":";
  out += std::to_string(this->points_.size());
  size_t present = 0;
  for (const auto &point : this->points_) {
    if (point.present)
      present++;
  }
  out += ",\"present\":";
  out += std::to_string(present);
  out += ",\"poll_ms\":";
  out += std::to_string(this->poll_duration_ms_);
  out += ",\"polls\":";
  out += std::to_string(this->poll_count_);
  out += ",\"uptime\":";
  out += std::to_string(millis() / 1000);
  out += ",\"tx\":";
  out += std::to_string(this->stats_.transactions);
  out += ",\"retries\":";
  out += std::to_string(this->stats_.retries);
  out += ",\"failures\":";
  out += std::to_string(this->stats_.failures);
  out += ",\"timeouts\":";
  out += std::to_string(this->stats_.timeouts);
  out += ",\"crc_errors\":";
  out += std::to_string(this->stats_.crc_errors);
  out += ",\"exceptions\":";
  out += std::to_string(this->stats_.exceptions);
  out += ",\"topology_len\":";
  out += std::to_string(this->topology_json_.size());
  out += ",\"values_len\":";
  out += std::to_string(this->values_json_.size());
  out += ",\"last_error\":\"";
  json_escape(out, this->last_error_.c_str());
  out += "\"}";
}

bool AutoNilan::write_point(const std::string &key, float value, std::string *error) {
  RuntimePoint *point = this->find_point_(key);
  if (point == nullptr || !point->present) {
    if (error != nullptr)
      *error = "unknown or unavailable point: " + key;
    return false;
  }
  if ((point->def->flags & PF_WRITABLE) == 0) {
    if (error != nullptr)
      *error = "point is read-only: " + key;
    return false;
  }
  if (point->def->reg != REG_HOLDING) {
    if (error != nullptr)
      *error = "point is not a holding register: " + key;
    return false;
  }

  if (point->def->kind == KIND_SELECT) {
    const uint8_t options = option_count(point->def->options);
    if (options > 0 && value > (float) (options - 1))
      value = (float) (options - 1);
  }
  if (value < (float) point->def->min_value)
    value = (float) point->def->min_value;
  if (value > (float) point->def->max_value)
    value = (float) point->def->max_value;

  const uint16_t raw = encode_(*point->def, value);
  ESP_LOGD(TAG, "Write '%s' reg %u value %.2f (raw %u)", key.c_str(), (unsigned) point->def->addr, value,
           (unsigned) raw);
  if (!this->write_raw_(point->def->addr, raw)) {
    if (error != nullptr)
      *error = "Modbus write failed for " + key;
    return false;
  }
  point->value = value;
  point->fresh = true;
  if (error != nullptr)
    error->clear();
  this->publish_payloads_();
  return true;
}

bool AutoNilan::press_point(const std::string &key, std::string *error) {
  RuntimePoint *point = this->find_point_(key);
  if (point == nullptr || !point->present) {
    if (error != nullptr)
      *error = "unknown or unavailable point: " + key;
    return false;
  }
  return this->write_point(key, (float) point->def->max_value, error);
}

void AutoNilan::reset_alarm() {
  if (this->profile_ == PROFILE_CTS602) {
    if (!this->write_raw_(400, 255))
      ESP_LOGW(TAG, "Alarm reset failed");
  } else if (this->profile_ == PROFILE_CTS400) {
    if (!this->write_raw_(30, 1))
      ESP_LOGW(TAG, "Alarm reset failed");
  }
}

}  // namespace auto_nilan
}  // namespace esphome
