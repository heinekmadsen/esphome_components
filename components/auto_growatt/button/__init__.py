import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import button

from .. import AutoGrowatt, ns

CONF_PARENT_ID = "auto_growatt_id"
CONF_ACTION = "action"

AutoGrowattButton = ns.class_("AutoGrowattButton", button.Button, cg.Component)

ACTION_COMMISSION = 0
ACTION_REQUEST_TOPOLOGY = 1
ACTION_DUMP_REGISTERS = 2

ACTIONS = {
    "commission": ACTION_COMMISSION,
    "request_topology": ACTION_REQUEST_TOPOLOGY,
    "dump_registers": ACTION_DUMP_REGISTERS,
}

CONFIG_SCHEMA = button.button_schema(AutoGrowattButton).extend(
    {
        cv.GenerateID(CONF_PARENT_ID): cv.use_id(AutoGrowatt),
        cv.Optional(CONF_ACTION, default="commission"): cv.enum(ACTIONS, lower=True),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_PARENT_ID])
    var = await button.new_button(config)
    cg.add(var.set_parent(hub))
    cg.add(var.set_action(config[CONF_ACTION]))
