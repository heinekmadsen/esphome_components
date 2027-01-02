import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import switch
from esphome.const import CONF_CHANNEL

from .. import MAX_ZONES, WavinAHC9000, ns

CONF_PARENT_ID = "wavinahc9000v4_id"
CONF_TYPE = "type"
CONF_ZONE = "zone"
CONF_MIN_SETPOINT = "min_setpoint"

WavinChildLockSwitch = ns.class_("WavinChildLockSwitch", switch.Switch)
WavinZoneEnableSwitch = ns.class_("WavinZoneEnableSwitch", switch.Switch)
WavinCoolingSwitch = ns.class_("WavinCoolingSwitch", switch.Switch)

CHILD_LOCK_SCHEMA = switch.switch_schema(WavinChildLockSwitch).extend(
    {
        cv.GenerateID(CONF_PARENT_ID): cv.use_id(WavinAHC9000),
        cv.Required(CONF_CHANNEL): cv.int_range(min=1, max=16),
        cv.Optional(CONF_TYPE, default="child_lock"): cv.one_of("child_lock", lower=True),
    }
)

# ON  = this room follows its external sensor
# OFF = this room follows its own Wavin thermostat
ZONE_SCHEMA = switch.switch_schema(WavinZoneEnableSwitch).extend(
    {
        cv.GenerateID(CONF_PARENT_ID): cv.use_id(WavinAHC9000),
        cv.Required(CONF_ZONE): cv.int_range(min=1, max=MAX_ZONES),
    }
)


# For the whole controller, as all channels share the same water.
COOLING_SCHEMA = switch.switch_schema(WavinCoolingSwitch).extend(
    {
        cv.GenerateID(CONF_PARENT_ID): cv.use_id(WavinAHC9000),
        cv.Required(CONF_TYPE): cv.one_of("cooling", lower=True),
        cv.Optional(CONF_MIN_SETPOINT, default=10.0): cv.float_range(min=5.0, max=30.0),
    }
)


def CONFIG_SCHEMA(config):
    """`type: cooling` selects the cooling switch, `zone:` the zone switch, `channel:` the child lock."""
    if isinstance(config, dict) and str(config.get(CONF_TYPE, "")).lower() == "cooling":
        return COOLING_SCHEMA(config)
    if isinstance(config, dict) and CONF_ZONE in config:
        if CONF_CHANNEL in config:
            raise cv.Invalid("'channel' cannot be combined with 'zone'")
        return ZONE_SCHEMA(config)
    return CHILD_LOCK_SCHEMA(config)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_PARENT_ID])
    var = await switch.new_switch(config)
    cg.add(var.set_parent(hub))

    if config.get(CONF_TYPE) == "cooling":
        cg.add(hub.set_cooling_switch(var))
        cg.add(hub.set_cooling_min_setpoint(config[CONF_MIN_SETPOINT]))
        return

    if CONF_ZONE in config:
        cg.add(var.set_zone(config[CONF_ZONE]))
        cg.add(hub.add_zone_enable_switch(config[CONF_ZONE], var))
        return

    ch = config[CONF_CHANNEL]
    cg.add(var.set_channel(ch))
    cg.add(hub.add_channel_child_lock_switch(ch, var))
