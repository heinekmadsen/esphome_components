# Growatt Inverter - manual and advanced configuration

## Component options

```yaml
auto_growatt:
  id: growatt
  uart_id: modbus_uart
  address: 1
  profile: auto
  update_interval: 30s
  receive_timeout: 1000ms
  inter_frame_delay: 1000000
  # flow_control_pin: GPIO3
```

| Option | Default | Meaning |
|---|---|---|
| `id` | required | Component id used by services and lambdas |
| `uart_id` | required | UART connected to the RS485 transceiver |
| `address` | `1` | Growatt Modbus slave address |
| `profile` | `auto` | `auto`, `sph`, or `sph_tl3` |
| `update_interval` | `30s` | Poll interval |
| `receive_timeout` | `1000ms` | Response timeout |
| `inter_frame_delay` | `1000000` | Minimum bus idle time, microseconds |
| `flow_control_pin` | none | DE/RE pin when UART does not drive it |

### UART

```yaml
uart:
  id: modbus_uart
  tx_pin: GPIO21
  rx_pin: GPIO20
  baud_rate: 9600
  stop_bits: 1
  parity: NONE
  flow_control_pin: GPIO3   # Rev2; GPIO10 on Rev1
```

Growatt uses 9600 8N1. The inverter requires about 850 ms between commands; the
component defaults to a 1 s gap. Do not add a second Modbus master.

## Profiles

Auto-detection reads holding register `43` first, then VPP DTC `30000`.
The following profiles are included:

- `sph` - SPH 3-6 kW, SPH 7-10 kW, and compatible SPA variants
- `sph_tl3` - SPH TL3 and SPA TL3

The DTC and detected model are published in the status JSON. A manual override
is available if a firmware reports an unexpected code.

## Text sensors

The integration needs `topology` and `values`; `status` is diagnostic.

```yaml
text_sensor:
  - platform: auto_growatt
    auto_growatt_id: growatt
    type: topology
    name: "Growatt Topology"
  - platform: auto_growatt
    auto_growatt_id: growatt
    type: values
    name: "Growatt Values"
  - platform: auto_growatt
    auto_growatt_id: growatt
    type: status
    name: "Growatt Status"
```

Large topology payloads are split into 2 KB UTF-8-safe chunks and reassembled by
the integration. The firmware also republishes when an API client connects.

## Services

```yaml
api:
  services:
    - service: growatt_commission
      then:
        - lambda: 'id(growatt).commission();'
    - service: growatt_request_topology
      then:
        - lambda: 'id(growatt).request_topology();'
    - service: growatt_dump_registers
      then:
        - lambda: 'id(growatt).dump_registers();'
    - service: growatt_write_point
      variables:
        key: string
        value: float
      then:
        - lambda: |-
            std::string err;
            if (!id(growatt).write_point(key, value, &err))
              ESP_LOGW("growatt", "write_point failed: %s", err.c_str());
    - service: growatt_write_window
      variables:
        key: string
        start: int
        stop: int
        enable: int
      then:
        - lambda: |-
            std::string err;
            if (!id(growatt).write_window(key, start, stop, enable, &err))
              ESP_LOGW("growatt", "write_window failed: %s", err.c_str());
```

`start` and `stop` use the Growatt encoding `hour * 256 + minute`.
The integration writes a window as one FC16 transaction so the inverter cannot
see a temporary overlap.

## Polling

The default read plan is:

- input `0-124`
- input `1000-1124`
- holding `0-124`
- holding `600-663`
- holding `1000-1124`

Each transaction is separated by the configured inter-frame delay. A failed
block is logged; other blocks continue. Use the register dump action when a
profile needs correction.

## Diagnostics

The status text sensor reports:

| Field | Meaning |
|---|---|
| `online` | Last poll succeeded |
| `commissioned` | Profile detected and points built |
| `profile` / `model` / `dtc` | Detected inverter |
| `points` / `present` | Profile points vs points with valid values |
| `fault` | Active fault indication |
| `poll_ms` / `polls` | Poll duration and count |
| `tx` / `retries` / `failures` / `timeouts` / `crc_errors` / `exceptions` | Modbus counters |
| `last_error` | Last human-readable error |
| `topology_len` / `values_len` | Payload sizes |

## Troubleshooting

| Problem | Try |
|---|---|
| No controller detected | Check VPP mode, A/B polarity, 9600 8N1, address 1, and that 485-1/485-2 is used |
| Values are zero | The register map may be wrong for this firmware; run the register dump |
| Writes revert | The inverter may require a block write or may be overridden by Growatt AI mode |
| Only some sensors work | The profile is a best-effort match; report the DTC and register dump |
| API disconnects | Check that the firmware is 0.1.0-beta.1 or newer; topology chunking is required |

## Known limitations

- SPH3600 is the first hardware validation target.
- Other Growatt families need hardware feedback.
- SPF off-grid uses USB/RS232 and is not supported by this RS485 path.
- Battery BMS data availability depends on the battery and firmware.
- Do not write undocumented holding registers.
