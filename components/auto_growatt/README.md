# Growatt Inverter - ESPHome

ESPHome firmware for Growatt RS485 inverters with automatic profile detection:

- SPH 3000-6000TL BL / BL-UP (single-phase hybrid)
- SPH 4000-10000TL3 BH-UP (three-phase hybrid)
- SPA variants that share the SPH register map

The component publishes a topology, live values and diagnostics for the companion
Home Assistant integration:

**[Growatt Inverter integration](https://github.com/nic6911/ha-growatt-inverter)**

> **Status:** beta. The SPH3600 path is the first hardware validation target.
> Other profiles are included as beta and may need register-map corrections.

## Wiring

The module's RJ45 socket is **not** wired like the Growatt RJ45 port. See the
dedicated guide:

**[Growatt connection guide](https://github.com/nic6911/ESP32_Modbus_Module/blob/main/docs/growatt-connection-guide.md)**

For SPH 3-6 kW and SPH TL3:

- Growatt `485-1` or `485-2`: pin 1 = B, pin 2 = GND, pin 5 = A (some SPH units use pin 4 = B; if there is no communication, try pin 4 instead of pin 1)
- Set the inverter RS485 setting to **VPP**
- Use USB-C power for the module
- 9600 baud, 8 data bits, no parity, 1 stop bit, address 1
- Use `485-1` if `485-2` is occupied by the battery BMS

## Flash

Ready-made YAML:

- **Rev2 module (GPIO3):** `esphome_example_code/rev2/growatt_sph_auto.yaml`
- **Rev1 module (GPIO10):** `esphome_example_code/rev1/growatt_sph_auto.yaml`

Or use [example_auto.yaml](example_auto.yaml). Set Wi-Fi credentials in
`secrets.yaml`, then install with ESPHome.

## What it does

- Detects the inverter from holding register 43, falling back to VPP DTC 30000
- Reads legacy Growatt blocks (`0-124`, `1000-1124`) with the required ~1 s gap
- Supports 16-bit and 32-bit high-word-first values
- Publishes topology, values and status JSON
- Splits a large topology into small API states; the integration reassembles it
- Exposes commission, topology request and raw-register dump actions
- Provides writable points and atomic Battery First / Grid First window writes

## Home Assistant integration

Install:

```text
https://github.com/nic6911/ha-growatt-inverter
```

Home Assistant normally discovers the ESPHome device automatically. The
integration creates sensors, controls and time-window entities from the topology.

## Controls

The SPH profile exposes:

- Priority mode
- AC charge enable
- Charge/discharge power rates and stop SOCs
- Export limit
- Battery First and Grid First time windows
- Power on/off

Time windows are written atomically as `[start, stop, enable]`. The integration
reads values back after a write; if the inverter rejects or reverts a value, it
is reported instead of being silently accepted.

## Known limitations

- Growatt protocol documents are only partially accurate; register behaviour
  varies by firmware.
- Only the SPH3600 path is hardware-validated in the first beta.
- Do not run another Modbus master on the same RS485 bus.
- SPF off-grid units use USB/RS232, not this RS485 path.
- Use the dump-register action when reporting an unsupported model.
