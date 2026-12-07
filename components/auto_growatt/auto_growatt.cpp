#include "auto_growatt.h"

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
namespace auto_growatt {

static const char *const TAG = "auto_growatt";
static constexpr size_t TEXT_STATE_CHUNK_SIZE = 2048;
static constexpr uint32_t TEXT_STATE_CHUNK_INTERVAL_MS = 300;
static constexpr size_t MAX_REGISTER_ADDRESS = 1200;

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

static void append_value(std::string &out, float value, int8_t scale_exp) {
  if (std::isnan(value)) {
    out += "null";
    return;
  }
  char buf[32];
  if (scale_exp <= -2) {
    snprintf(buf, sizeof(buf), "%.2f", value);
  } else if (scale_exp == -1) {
    snprintf(buf, sizeof(buf), "%.1f", value);
  } else {
    snprintf(buf, sizeof(buf), "%.0f", value);
  }
  out += buf;
}

void AutoGrowatt::setup() {
  this->input_raw_.assign(MAX_REGISTER_ADDRESS, 0xFFFF);
  this->holding_raw_.assign(MAX_REGISTER_ADDRESS, 0xFFFF);
  modbus_setup_gpio(this->flow_control_pin_);

  uint32_t baud = 9600;
  if (this->parent_ != nullptr) {
    const uint32_t parent_baud = this->parent_->get_baud_rate();
    if (parent_baud != 0)
      baud = parent_baud;
  }
  modbus_compute_timing(baud, this->timing_);

  ESP_LOGCONFIG(TAG, "Growatt auto-detect hub (addr=%u baud=%u inter=%uus timeout=%ums flow_control=%s)",
                (unsigned) this->address_, (unsigned) baud, (unsigned) this->timing_.inter_frame_us,
                (unsigned) this->timing_.rx_timeout_ms,
                this->flow_control_pin_ != nullptr ? "external pin" : "uart bus");
}

void AutoGrowatt::dump_config() {
  ESP_LOGCONFIG(TAG, "Growatt auto-detect:");
  ESP_LOGCONFIG(TAG, "  Address: %u", (unsigned) this->address_);
  ESP_LOGCONFIG(TAG, "  Profile override: %s", this->profile_override_.c_str());
  ESP_LOGCONFIG(TAG, "  Profile: %s", this->profile_ == nullptr ? "unknown" : this->profile_->key);
  ESP_LOGCONFIG(TAG, "  DTC: %u", (unsigned) this->dtc_);
  ESP_LOGCONFIG(TAG, "  Model: %s", this->model_name_.c_str());
  ESP_LOGCONFIG(TAG, "  Commissioned: %s", this->commissioned_ ? "yes" : "no");
  ESP_LOGCONFIG(TAG, "  Points: %u", (unsigned) this->points_.size());
  ESP_LOGCONFIG(TAG, "  Receive timeout: %ums", (unsigned) this->timing_.rx_timeout_ms);
}

void AutoGrowatt::set_error_(const std::string &error) {
  if (this->last_error_ != error) {
    this->last_error_ = error;
    if (!error.empty())
      ESP_LOGW(TAG, "%s", error.c_str());
  }
}

bool AutoGrowatt::read_block_(uint8_t reg_type, uint16_t address, uint16_t count, std::vector<uint16_t> &out) {
  const uint8_t fc = reg_type == REG_HOLDING ? 0x03 : 0x04;
  return modbus_read_registers(*this, this->flow_control_pin_, this->address_, fc, address, count, out, this->timing_,
                               this->stats_);
}

bool AutoGrowatt::write_block_(uint16_t address, const uint16_t *values, uint16_t count) {
  return modbus_write_registers(*this, this->flow_control_pin_, this->address_, address, values, count, this->timing_,
                                this->stats_);
}

bool AutoGrowatt::detect_profile_() {
  this->profile_ = nullptr;
  this->dtc_ = 0;
  this->model_name_.clear();

  if (this->profile_override_ != "auto" && !this->profile_override_.empty()) {
    this->profile_ = profile_by_key(this->profile_override_.c_str());
    if (this->profile_ == nullptr) {
      this->set_error_("unknown Growatt profile: " + this->profile_override_);
      return false;
    }
    this->model_name_ = this->profile_->name;
    return true;
  }

  uint16_t dtc = 0;
  std::vector<uint16_t> raw;
  if (this->read_block_(REG_HOLDING, 43, 1, raw) && !raw.empty())
    dtc = raw[0];
  if (dtc == 0 || dtc == 0xFFFF) {
    raw.clear();
    if (this->read_block_(REG_HOLDING, 30000, 1, raw) && !raw.empty())
      dtc = raw[0];
  }

  if (dtc != 0 && dtc != 0xFFFF) {
    this->dtc_ = dtc;
    this->profile_ = profile_for_dtc(dtc);
    if (this->profile_ == nullptr) {
      this->set_error_("unsupported Growatt DTC " + std::to_string(dtc));
      return false;
    }
    this->model_name_ = this->profile_->name;
    return true;
  }

  // Fallback: a responding hybrid storage map. This keeps an unknown but
  // compatible SPH/SPA unit usable; the detected profile is published.
  raw.clear();
  if (this->read_block_(REG_INPUT, 1014, 1, raw) && !raw.empty() && raw[0] != 0xFFFF) {
    this->profile_ = profile_by_key("sph");
    this->model_name_ = "Growatt SPH (auto-detected by storage registers)";
    return this->profile_ != nullptr;
  }

  this->set_error_("no Growatt controller detected");
  return false;
}

size_t AutoGrowatt::words_(const PointDef &def) {
  return (def.dtype == DT_U32 || def.dtype == DT_I32) ? 2 : 1;
}

void AutoGrowatt::build_point_list_() {
  this->points_.clear();
  if (this->profile_ == nullptr)
    return;
  this->points_.reserve(this->profile_->point_count);
  for (size_t i = 0; i < this->profile_->point_count; i++) {
    RuntimePoint point;
    point.def = &this->profile_->points[i];
    point.present = true;
    this->points_.push_back(point);
  }
}

float AutoGrowatt::decode_(const PointDef &def, const std::vector<uint16_t> &raw) {
  if (def.addr >= raw.size())
    return NAN;
  uint32_t value = raw[def.addr];
  if (value == 0xFFFF)
    return NAN;
  if (words_(def) == 2) {
    if (def.addr + 1 >= raw.size() || raw[def.addr + 1] == 0xFFFF)
      return NAN;
    value = (value << 16) | raw[def.addr + 1];
  }
  int32_t signed_value = (int32_t) value;
  if (def.dtype == DT_I16)
    signed_value = (int16_t) value;
  if (def.dtype == DT_I32 || def.dtype == DT_I16)
    value = (uint32_t) signed_value;
  const float human = (float) (def.dtype == DT_I32 || def.dtype == DT_I16 ? (int32_t) value : value);
  return human * powf(10.0f, (float) def.scale_exp);
}

uint16_t AutoGrowatt::encode_(const PointDef &def, float human) {
  const double scaled = (double) human / pow(10.0, (double) def.scale_exp);
  int32_t raw = (int32_t) lround(scaled);
  if (raw < 0)
    raw = 0;
  if (raw > 65535)
    raw = 65535;
  return (uint16_t) raw;
}

bool AutoGrowatt::poll_once_() {
  bool any_ok = false;
  std::vector<uint16_t> raw;

  auto read_into = [&](uint8_t reg_type, uint16_t start, uint16_t count, std::vector<uint16_t> &target) {
    raw.clear();
    if (!this->read_block_(reg_type, start, count, raw) || raw.size() < count)
      return false;
    for (size_t i = 0; i < count && start + i < target.size(); i++)
      target[start + i] = raw[i];
    any_ok = true;
    return true;
  };

  read_into(REG_INPUT, 0, 125, this->input_raw_);
  read_into(REG_INPUT, 1000, 125, this->input_raw_);
  read_into(REG_HOLDING, 0, 125, this->holding_raw_);
  read_into(REG_HOLDING, 600, 64, this->holding_raw_);
  read_into(REG_HOLDING, 1000, 125, this->holding_raw_);

  for (auto &point : this->points_) {
    const auto &raw_values = point.def->reg == REG_HOLDING ? this->holding_raw_ : this->input_raw_;
    point.value = decode_(*point.def, raw_values);
    point.present = !std::isnan(point.value);
  }

  this->online_ = any_ok;
  if (any_ok) {
    this->last_success_ms_ = millis();
    this->last_error_.clear();
  } else {
    this->set_error_(this->commissioned_ ? "all Growatt Modbus reads failed" : "Growatt controller not responding");
  }
  this->poll_count_++;
  return any_ok;
}

void AutoGrowatt::commission() {
  this->commission_attempts_++;
  this->last_commission_attempt_ms_ = millis();
  this->commissioned_ = false;
  this->points_.clear();
  this->topology_json_.clear();

  ESP_LOGI(TAG, "Commissioning (attempt %u)", (unsigned) this->commission_attempts_);
  if (!this->detect_profile_()) {
    this->build_status_(this->status_json_);
    if (this->status_sensor_ != nullptr)
      this->status_sensor_->publish_state(this->status_json_);
    return;
  }

  this->build_point_list_();
  this->commissioned_ = true;
  this->last_error_.clear();
  ESP_LOGI(TAG, "Detected %s (DTC %u), %u points", this->profile_->key, (unsigned) this->dtc_,
           (unsigned) this->points_.size());
  this->build_topology_(this->topology_json_);
  this->topology_dirty_ = true;
  this->poll_once_();
  this->publish_payloads_();
}

void AutoGrowatt::update() {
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

void AutoGrowatt::request_topology() {
  if (!this->commissioned_)
    return;
  if (this->topology_json_.empty())
    this->build_topology_(this->topology_json_);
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
    while (end < this->topology_json_.size() && ((uint8_t) this->topology_json_[end] & 0xC0) == 0x80)
      end--;
    offset = end;
  }
  this->topology_publish_parts_ = parts;
  this->topology_publish_part_ = 0;
  this->topology_publish_offset_ = 0;
  this->topology_publish_active_ = true;
  this->topology_publish_next_ms_ = millis();
}

void AutoGrowatt::loop() {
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
    if (!this->api_client_requested_ && (uint32_t) (millis() - this->api_client_seen_ms_) >= 1000) {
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

void AutoGrowatt::publish_topology_chunk_() {
  if (!this->topology_publish_active_ || this->topology_sensor_ == nullptr ||
      this->topology_publish_part_ >= this->topology_publish_parts_) {
    this->topology_publish_active_ = false;
    return;
  }

  const size_t part = this->topology_publish_part_;
  const size_t start = this->topology_publish_offset_;
  size_t end = std::min(start + TEXT_STATE_CHUNK_SIZE, this->topology_json_.size());
  while (end < this->topology_json_.size() && ((uint8_t) this->topology_json_[end] & 0xC0) == 0x80)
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

void AutoGrowatt::build_topology_(std::string &out) {
  out.clear();
  out.reserve(32768);
  out += "{\"version\":1,\"profile\":\"";
  out += this->profile_ == nullptr ? "unknown" : this->profile_->key;
  out += "\",\"model\":\"";
  json_escape(out, this->model_name_.c_str());
  out += "\",\"dtc\":";
  out += std::to_string(this->dtc_);
  out += ",\"points\":[";

  bool first = true;
  for (const auto &point : this->points_) {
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
    out += ",\"words\":";
    out += std::to_string((unsigned) words_(def));
    out += ",\"type\":\"";
    out += dtype_name(def.dtype);
    out += "\",\"scale\":";
    out += std::to_string((int) def.scale_exp);
    out += ",\"signed\":";
    out += (def.dtype == DT_I16 || def.dtype == DT_I32) ? "true" : "false";
    if (def.kind == KIND_NUMBER || def.kind == KIND_SELECT || def.kind == KIND_SWITCH || def.kind == KIND_TIME) {
      out += ",\"min\":";
      out += std::to_string((int) def.min_value);
      out += ",\"max\":";
      out += std::to_string((int) def.max_value);
    } else {
      out += ",\"min\":null,\"max\":null";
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
    out += (def.flags & PF_DIAGNOSTIC) != 0 ? "true" : "false";
    out += ",\"disabled\":";
    out += (def.flags & PF_DISABLED) != 0 ? "true" : "false";
    out += ",\"device_class\":";
    if (def.device_class == nullptr || def.device_class[0] == '\0') {
      out += "null";
    } else {
      out += '"';
      json_escape(out, def.device_class);
      out += '"';
    }
    out += ",\"state_class\":";
    if (def.state_class == nullptr || def.state_class[0] == '\0') {
      out += "null";
    } else {
      out += '"';
      json_escape(out, def.state_class);
      out += '"';
    }
    out += '}';
  }
  out += "]}";
}

void AutoGrowatt::build_values_(std::string &out) {
  out.clear();
  out.reserve(8192);
  out += "{\"ts\":";
  out += std::to_string(millis() / 1000);
  out += ",\"online\":";
  out += this->online_ ? "true" : "false";
  out += ",\"profile\":\"";
  out += this->profile_ == nullptr ? "unknown" : this->profile_->key;
  out += "\",\"values\":{";
  bool first = true;
  for (const auto &point : this->points_) {
    if (!point.present || std::isnan(point.value))
      continue;
    if (!first)
      out += ',';
    first = false;
    out += '"';
    json_escape(out, point.def->key);
    out += "\":";
    append_value(out, point.value, point.def->scale_exp);
  }
  out += "}}";
}

void AutoGrowatt::build_status_(std::string &out) {
  out.clear();
  out.reserve(1024);
  size_t present = 0;
  for (const auto &point : this->points_) {
    if (point.present)
      present++;
  }
  bool fault = false;
  if (this->input_raw_.size() > 0 && this->input_raw_[0] == 3)
    fault = true;
  for (const auto &point : this->points_) {
    if (point.def->reg == REG_INPUT && point.def->kind == KIND_SENSOR && strncmp(point.def->key, "fault_", 6) == 0) {
      if (point.def->addr < this->input_raw_.size() && this->input_raw_[point.def->addr] != 0 &&
          this->input_raw_[point.def->addr] != 0xFFFF)
        fault = true;
    }
  }

  out += "{\"online\":";
  out += this->online_ ? "true" : "false";
  out += ",\"commissioned\":";
  out += this->commissioned_ ? "true" : "false";
  out += ",\"profile\":\"";
  out += this->profile_ == nullptr ? "unknown" : this->profile_->key;
  out += "\",\"model\":\"";
  json_escape(out, this->model_name_.c_str());
  out += "\",\"dtc\":";
  out += std::to_string(this->dtc_);
  out += ",\"points\":";
  out += std::to_string(this->points_.size());
  out += ",\"present\":";
  out += std::to_string(present);
  out += ",\"fault\":";
  out += fault ? "true" : "false";
  out += ",\"poll_ms\":";
  out += std::to_string(this->poll_duration_ms_);
  out += ",\"polls\":";
  out += std::to_string(this->poll_count_);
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

void AutoGrowatt::publish_payloads_() {
  this->build_values_(this->values_json_);
  this->build_status_(this->status_json_);
  if (this->topology_dirty_ && this->commissioned_) {
    this->build_topology_(this->topology_json_);
    this->request_topology();
    this->topology_dirty_ = false;
  }
  if (this->values_sensor_ != nullptr)
    this->values_sensor_->publish_state(this->values_json_);
  if (this->status_sensor_ != nullptr)
    this->status_sensor_->publish_state(this->status_json_);
}

AutoGrowatt::RuntimePoint *AutoGrowatt::find_point_(const std::string &key) {
  for (auto &point : this->points_) {
    if (key == point.def->key)
      return &point;
  }
  return nullptr;
}

bool AutoGrowatt::write_point(const std::string &key, float value, std::string *error) {
  RuntimePoint *point = this->find_point_(key);
  if (point == nullptr) {
    if (error != nullptr)
      *error = "unknown point: " + key;
    return false;
  }
  if ((point->def->flags & PF_WRITABLE) == 0 || point->def->reg != REG_HOLDING) {
    if (error != nullptr)
      *error = "point is not writable: " + key;
    return false;
  }
  const uint16_t raw = encode_(*point->def, value);
  if (!this->write_block_(point->def->addr, &raw, 1)) {
    if (error != nullptr)
      *error = "write failed: " + key;
    return false;
  }
  this->holding_raw_[point->def->addr] = raw;
  if (error != nullptr)
    error->clear();
  this->publish_payloads_();
  return true;
}

bool AutoGrowatt::write_window(const std::string &key, int start, int stop, int enable, std::string *error) {
  RuntimePoint *start_point = this->find_point_(key + "_start");
  RuntimePoint *stop_point = this->find_point_(key + "_stop");
  if (start_point == nullptr || stop_point == nullptr || start_point->def->addr + 1 != stop_point->def->addr) {
    if (error != nullptr)
      *error = "unknown time window: " + key;
    return false;
  }
  const uint16_t values[3] = {(uint16_t) std::max(0, std::min(2359, start)),
                              (uint16_t) std::max(0, std::min(2359, stop)),
                              (uint16_t) (enable != 0 ? 1 : 0)};
  if (!this->write_block_(start_point->def->addr, values, 3)) {
    if (error != nullptr)
      *error = "window write failed: " + key;
    return false;
  }
  for (size_t i = 0; i < 3; i++)
    this->holding_raw_[start_point->def->addr + i] = values[i];
  if (error != nullptr)
    error->clear();
  this->publish_payloads_();
  return true;
}

void AutoGrowatt::dump_registers() {
  auto dump = [](const char *label, const std::vector<uint16_t> &values, size_t start, size_t count) {
    std::string line;
    line.reserve(count * 5 + 32);
    line += label;
    line += ":";
    for (size_t i = 0; i < count && start + i < values.size(); i++) {
      char buf[8];
      snprintf(buf, sizeof(buf), " %04X", values[start + i]);
      line += buf;
    }
    ESP_LOGI(TAG, "%s", line.c_str());
  };
  dump("IR 0", this->input_raw_, 0, 125);
  dump("IR 1000", this->input_raw_, 1000, 125);
  dump("HR 0", this->holding_raw_, 0, 125);
  dump("HR 600", this->holding_raw_, 600, 64);
  dump("HR 1000", this->holding_raw_, 1000, 125);
}

}  // namespace auto_growatt
}  // namespace esphome
