// Cooling for the AHC 9000, by reversing the actuator polarity.
//
// The controller only opens a channel's valves when the room is colder than its
// setpoint, also with the documented COOL MODE bit (packed configuration, 0x2000)
// set. Flipping the channel's bit in the actuator polarity register makes it
// drive the output when the room is warmer.

#include "wavin_ahc9000.h"
#include "wavin_zone_logic.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <cmath>

namespace esphome {
namespace wavinahc9000v4 {

static const char *const TAG = "wavinahc9000v4.cooling";

void WavinAHC9000::cooling_load_() {
  if (this->cooling_switch_ == nullptr || this->cooling_.magic == WAVIN_COOLING_MAGIC) return;
  // In flash also on ESP8266, where the default doesn't survive a power cut. Two
  // controllers can share one board, so each has its own.
  this->cooling_pref_ =
      global_preferences->make_preference<CoolingState>(WAVIN_COOLING_MAGIC + this->modbus_address_, true);
  if (!this->cooling_pref_.load(&this->cooling_) || this->cooling_.magic != WAVIN_COOLING_MAGIC) {
    this->cooling_ = CoolingState{};
    this->cooling_.magic = WAVIN_COOLING_MAGIC;
  }
  this->cooling_due_ = true;
  this->cooling_switch_->publish_state(this->is_cooling());
}

bool WavinAHC9000::cooling_save_() { return this->cooling_pref_.save(&this->cooling_) && global_preferences->sync(); }

void WavinAHC9000::set_cooling(bool on) {
  this->cooling_load_();  // an automation can run before setup()
  if (on == this->is_cooling()) return;
  // Also goes through RESTORING when nothing was changed yet; the next step finds nothing to do.
  this->cooling_.phase = on ? CoolingPhase::COOLING : CoolingPhase::RESTORING;
  if (!this->cooling_save_()) ESP_LOGW(TAG, "Cooling state not saved");
  this->cooling_due_ = true;
}

// A channel that follows an external sensor is written a shifted setpoint, so
// its room's own target says whether it is closed.
float WavinAHC9000::cooling_target_(uint8_t channel) const {
  const uint16_t bit = (uint16_t) (1u << (channel - 1));
  for (const auto &zone : this->zones_.zones)
    if (zone.enabled && (zone.channel_mask & bit)) return zone.target_c;
  const auto it = this->channels_.find(channel);
  return it == this->channels_.end() ? NAN : it->second.setpoint_c;
}

void WavinAHC9000::cooling_tick_() {
  if (this->cooling_switch_ == nullptr || this->cooling_.phase == CoolingPhase::IDLE) return;
  const uint32_t now = millis();
  if (!this->cooling_due_ && (uint32_t) (now - this->cooling_checked_ms_) < COOLING_CHECK_MS) return;
  this->cooling_checked_ms_ = now;
  this->cooling_due_ = false;

  CoolingChannels channels;
  for (uint8_t ch : this->active_channels_) {
    const auto it = this->channels_.find(ch);
    const bool seen =
        it != this->channels_.end() && it->second.config_read && this->primary_elem_checked_ms_[ch - 1] != 0;
    const bool connected = seen && it->second.primary_index > 0 && !it->second.all_tp_lost;
    const bool off = seen && it->second.mode == climate::CLIMATE_MODE_OFF;
    channels.add(ch, seen, connected, off, this->cooling_target_(ch), this->cooling_min_setpoint_c_);
  }

  // Three registers, though only the last is needed: no other request here has a
  // reply of that length, so a late reply can't be taken for this one.
  auto read = [this](uint16_t &value) {
    std::vector<uint16_t> regs;
    if (!this->read_registers(CAT_MAIN, 0, MAIN_ACTUATOR_POLARITY - 2, 3, regs) || regs.size() != 3) return false;
    value = regs[2];
    return true;
  };
  auto write = [this](uint16_t value) { this->write_register(CAT_MAIN, 0, MAIN_ACTUATOR_POLARITY, value); };
  auto save = [this]() { return this->cooling_save_(); };

  const bool cooling = this->is_cooling();
  uint16_t current = 0;
  switch (cooling_step(this->cooling_, channels.known, channels.in_use, current, read, write, save)) {
    case CoolingResult::NOT_READ:
      ESP_LOGW(TAG, "Polarity not read, trying again in a minute");
      return;
    case CoolingResult::NOT_SAVED:
      ESP_LOGE(TAG, "Original polarity could not be saved, so nothing is reversed");
      return;
    case CoolingResult::NOT_CONFIRMED:
      ESP_LOGW(TAG, "Polarity change not confirmed, trying again in a minute");
      return;
    case CoolingResult::WRITTEN:
    case CoolingResult::UNCHANGED:
      break;
  }
  this->polarity_ = current;
  this->polarity_valid_ = cooling;
  if (cooling) {
    ESP_LOGD(TAG, "Cooling, polarity 0x%04X (original 0x%04X)", (unsigned) current, (unsigned) this->cooling_.baseline);
  } else {
    ESP_LOGI(TAG, "Original polarity restored (0x%04X)", (unsigned) current);
  }
}

}  // namespace wavinahc9000v4
}  // namespace esphome
