#include "auto_growatt_button.h"

#include "esphome/core/log.h"

namespace esphome {
namespace auto_growatt {

static const char *const TAG = "auto_growatt.button";

void AutoGrowattButton::dump_config() {
  LOG_BUTTON("  ", "Growatt button", this);
  ESP_LOGCONFIG(TAG, "  Action: %u", (unsigned) this->action_);
}

void AutoGrowattButton::press_action() {
  if (this->parent_ == nullptr) {
    ESP_LOGW(TAG, "Button pressed but hub is missing");
    return;
  }
  switch (this->action_) {
    case ACTION_COMMISSION:
      this->parent_->commission();
      break;
    case ACTION_REQUEST_TOPOLOGY:
      this->parent_->request_topology();
      break;
    case ACTION_DUMP_REGISTERS:
      this->parent_->dump_registers();
      break;
    default:
      break;
  }
}

}  // namespace auto_growatt
}  // namespace esphome
