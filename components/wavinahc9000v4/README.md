# Wavin AHC9000 — ESPHome V4

This is the ESPHome firmware for a Wavin AHC9000 / Jablotron AC-116 heating
controller. It automatically finds the heating zones and works with the
companion Home Assistant integration:

**[Wavin Floor Heating integration](https://github.com/nic6911/ha-wavin-floor-heating)**

[![Open in Marketplace](https://my.home-assistant.io/badges/hacs_repository.svg)](https://my.home-assistant.io/redirect/hacs_repository/?owner=nic6911&repository=ha-wavin-floor-heating&category=integration)

<a href="https://github.com/nic6911/ha-wavin-floor-heating"><img src="docs/integration-repo-qr.png" width="170" alt="QR code for the Home Assistant integration"></a>

No MQTT. One Home Assistant device per zone. No per-channel YAML editing.

---

## Start here

### 1. Wire the ESP32

Connect the AHC RS-485 A/B wires to your ESP32 RS-485 module.

For the ESP32 Modbus Module hardware, use the configuration in
**[example_auto.yaml](example_auto.yaml)**:

- UART TX: GPIO21
- UART RX: GPIO20
- RS-485 direction: GPIO3
- Baud rate: `38400`

For another board, change the UART pins in the YAML.

### 2. Flash the firmware

1. Open ESPHome.
2. Create a new device.
3. Paste **[example_auto.yaml](example_auto.yaml)**.
4. Set your Wi-Fi credentials.
5. Install it to the ESP32.

The firmware starts scanning all 16 AHC channels and publishes the zones it
finds. Leave it running.

### Two AHC9000 controllers on one RS-485 bus

This firmware supports two controllers on one bus and one ESP32. Use
**[example_dual.yaml](example_dual.yaml)**; it sets addresses 2 and 3, creates
two topology sensors and exposes separate `wavin_a_*` / `wavin_b_*` services.

The service prefixes are independent of the Modbus addresses. If your controllers
use addresses 1 and 2, only change `modbus_address`; keep `service_prefix` and
the YAML service names unchanged.

The shared `flow_control_pin` must be declared with `allow_other_uses: true` on
both component instances. Keep the two update intervals slightly offset, as in
the example, so the controllers are polled one at a time.

### 3. Install the Home Assistant integration

1. Go to **Settings → Marketplace**.
2. Select **Add from link**.
3. Enter this repository:

   `https://github.com/nic6911/ha-wavin-floor-heating`

4. If Marketplace asks for a type, choose **Integration**.
5. Open **Wavin Floor Heating** and select **Install**.
6. If Home Assistant asks to restart, restart it.
7. Home Assistant normally discovers the module. Select **Configure** on the
   discovered **Wavin AHC9000** card and confirm. No IP address is needed.
8. If discovery does not appear, go to **Settings → Devices & services →
   Add integration**, select **Wavin AHC9000 Zones**, and enter the ESP32
   address as a fallback. Leave the Noise key empty unless you enabled ESPHome
   API encryption.

The zones appear as devices named like `Zone (1+2)` or `Zone (16)`.

---

## What you get

- One device per AHC zone
- Thermostat with heat/off and setpoint control
- Current temperature and battery
- Floor temperature and floor limits only on IR thermostats
- Child lock switch
- ESP32 Wi-Fi RSSI
- Optional **Sync all zones to zone (x)** switch

Setpoints follow the physical wall thermostat. Home Assistant only writes a
setpoint when you change it there.

## Automatic zone changes

When you add, remove, or regroup channels in the AHC controller, the firmware
picks it up automatically. No recompile and no YAML editing.

The integration adds or removes the Home Assistant devices on the next update.

## Floor sensors

The AHC9000 reports floor-sensor presence per channel. The integration creates
floor entities only where an IR thermostat actually has a floor probe:

- `Floor temperature`
- `Floor limits` climate with low/high floor temperature settings
- `Floor control` switch for the controller's floor-sensing enable bit

Thermostats without a floor probe get none of these entities.

## External room sensors

The integration can make a zone follow any Home Assistant temperature sensor
without editing YAML. The ESPHome firmware exposes two services used by the
integration:

- `wavin_zone_push_temperature` (`zone`, `temperature`)
- `wavin_zone_push_unavailable` (`zone`)

The integration subscribes to the selected HA sensor and calls these services.
The existing AHC bias logic keeps the controller in control and falls back to
the wall thermostat when the sensor disappears or times out.

> **Important:** external sensor control writes the AHC setpoint at most once
> every **60 minutes** by default, with a **0.5 °C deadband**. These setpoints
> are stored in the AHC9000's non-volatile memory. Lowering `min_write_interval`
> shortens EEPROM life and should only be done for temporary diagnostics.

The dual-controller example exposes the same services as `wavin_a_*` and
`wavin_b_*`.

## Cooling (experimental)

Heating is the default, and if you never cool you can skip this section. If your
heat source can cool, add one master switch for the whole controller. It starts
off. When it is on, zones open when they are **warmer** than their setpoint:

```yaml
switch:
  - platform: wavinahc9000v4
    wavinahc9000v4_id: wavin
    name: "Cooling"
    type: cooling
    # min_setpoint: 10     # a zone at or below this stays closed
```

It applies to every zone, because they share the same water. With two
controllers, add one switch for each.

It works by reversing the actuator polarity. The COOL MODE bit in the register map
is not used, because it did not reverse the valves. The original polarity is saved
first and put back when you turn cooling off, also after a reboot.

- **Nothing here protects against condensation.** Limit the water temperature at
  the heat source, and make sure it can run when few valves are open.
- Zones that are off, at or below `min_setpoint`, or without their thermostat are
  not reversed: they would otherwise be open all the time.
- The controller's pump and boiler relays follow rooms that are colder than their
  setpoint. Check what they are wired to.
- Overload, frost protection, floor limits, window contacts and the periodic valve
  exercise have not been tested on a reversed channel.
- **Turn cooling off and wait for `Original polarity restored` in the log before
  you remove the switch from your YAML, change `modbus_address` or erase the
  flash.** If the saved state is lost while channels are reversed, heating and
  cooling stay swapped.

Tested on a simulated controller. The same switch in `wavinahc9000v3` was tested
on a real AHC 9000 with normally closed actuators: they follow the switch in both
directions. The water was warm, so cooling with cold water is the part that is
still to be confirmed.

## Sync all zones

The sync switch copies the first available zone's setpoint to all other zones.
Turn it off to make the zones independent again.

If you rename the master zone device in Home Assistant, the sync switch text
follows that name.

## Troubleshooting

| Problem | Try |
|---|---|
| No zones in HA | Check that the firmware uses `auto_zones: true` and has the `topology` text sensor |
| Cannot add the integration | Check the ESP32 IP and that TCP port `6053` is reachable |
| Zones show but controls fail | Update firmware and integration together |
| ESP32 offline | Check Wi-Fi and the RSSI sensor |
| Old zone names or devices remain | Reload the integration |

## Advanced

Normal installations should use the automatic mode above.

For manual per-channel YAML, external room sensors, floor-probe climates, child
lock, repair buttons, and all component options, see
**[MANUAL.md](MANUAL.md)**.

The only hardware-specific example files are:

- **[example_auto.yaml](example_auto.yaml)** — normal automatic setup
- **[example_manual.yaml](example_manual.yaml)** — advanced manual setup

## Firmware family

- `wavinahc9000v4` — automatic zones + Home Assistant integration
- Legacy `wavinahc9000v3` — previous manual/community component

Use V4 for new installations.
