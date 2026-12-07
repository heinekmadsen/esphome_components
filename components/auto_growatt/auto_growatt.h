#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/uart/uart.h"
#include "esphome/core/component.h"
#include "esphome/core/gpio.h"

#include "growatt_profiles.h"
#include "modbus_rtu.h"

namespace esphome {
namespace auto_growatt {

class AutoGrowatt : public PollingComponent, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_address(uint8_t address) { this->address_ = address; }
  void set_profile(const std::string &profile) { this->profile_override_ = profile; }
  void set_flow_control_pin(GPIOPin *pin) { this->flow_control_pin_ = pin; }
  void set_receive_timeout_ms(uint32_t ms) { this->timing_.rx_timeout_ms = ms; }
  void set_inter_frame_delay_us(uint32_t us) { this->timing_.inter_frame_us = us; }

  void set_topology_text_sensor(text_sensor::TextSensor *sensor) { this->topology_sensor_ = sensor; }
  void set_values_text_sensor(text_sensor::TextSensor *sensor) { this->values_sensor_ = sensor; }
  void set_status_text_sensor(text_sensor::TextSensor *sensor) { this->status_sensor_ = sensor; }

  void commission();
  void request_topology();
  void dump_registers();
  bool write_point(const std::string &key, float value, std::string *error);
  bool write_window(const std::string &key, int start, int stop, int enable, std::string *error);

  const std::string &topology_json() const { return this->topology_json_; }
  const std::string &values_json() const { return this->values_json_; }
  const std::string &status_json() const { return this->status_json_; }

  bool commissioned() const { return this->commissioned_; }
  const char *profile_key() const { return this->profile_ == nullptr ? "unknown" : this->profile_->key; }

 protected:
  struct RuntimePoint {
    const PointDef *def{nullptr};
    float value{NAN};
    bool present{false};
  };

  bool detect_profile_();
  void build_point_list_();
  bool poll_once_();
  void publish_payloads_();
  bool read_block_(uint8_t reg_type, uint16_t address, uint16_t count, std::vector<uint16_t> &out);
  bool write_block_(uint16_t address, const uint16_t *values, uint16_t count);
  RuntimePoint *find_point_(const std::string &key);
  static float decode_(const PointDef &def, const std::vector<uint16_t> &raw);
  static uint16_t encode_(const PointDef &def, float human);
  static size_t words_(const PointDef &def);
  void build_topology_(std::string &out);
  void build_values_(std::string &out);
  void build_status_(std::string &out);
  void publish_topology_chunk_();
  void set_error_(const std::string &error);

  uint8_t address_{1};
  GPIOPin *flow_control_pin_{nullptr};
  ModbusTiming timing_;
  ModbusStats stats_;

  std::string profile_override_{"auto"};
  const ProfileDef *profile_{nullptr};
  uint16_t dtc_{0};
  std::string model_name_;
  bool commissioned_{false};
  uint32_t commission_attempts_{0};
  uint32_t last_commission_attempt_ms_{0};

  std::vector<RuntimePoint> points_;
  std::vector<uint16_t> input_raw_;
  std::vector<uint16_t> holding_raw_;

  uint32_t poll_duration_ms_{0};
  uint32_t last_poll_ms_{0};
  uint32_t last_success_ms_{0};
  uint32_t poll_count_{0};
  bool online_{false};
  bool topology_dirty_{true};
  bool topology_publish_active_{false};
  bool api_client_seen_{false};
  bool api_client_requested_{false};
  uint32_t api_client_seen_ms_{0};
  size_t topology_publish_part_{0};
  size_t topology_publish_parts_{0};
  size_t topology_publish_offset_{0};
  uint32_t topology_publish_next_ms_{0};
  std::string last_error_;

  std::string topology_json_;
  std::string values_json_;
  std::string status_json_;

  text_sensor::TextSensor *topology_sensor_{nullptr};
  text_sensor::TextSensor *values_sensor_{nullptr};
  text_sensor::TextSensor *status_sensor_{nullptr};
};

}  // namespace auto_growatt
}  // namespace esphome
