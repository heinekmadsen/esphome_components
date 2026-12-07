#pragma once

#include "esphome/components/button/button.h"
#include "esphome/core/component.h"

#include "../auto_growatt.h"

namespace esphome {
namespace auto_growatt {

class AutoGrowattButton : public button::Button, public Component {
 public:
  enum Action : uint8_t {
    ACTION_COMMISSION = 0,
    ACTION_REQUEST_TOPOLOGY = 1,
    ACTION_DUMP_REGISTERS = 2,
  };

  void set_parent(AutoGrowatt *parent) { this->parent_ = parent; }
  void set_action(uint8_t action) { this->action_ = action; }
  void dump_config() override;

 protected:
  void press_action() override;

  AutoGrowatt *parent_{nullptr};
  uint8_t action_{ACTION_COMMISSION};
};

}  // namespace auto_growatt
}  // namespace esphome
