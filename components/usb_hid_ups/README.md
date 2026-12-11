# usb_hid_ups

The `usb_hid_ups` hub gathers data from a USB HID UPS through `usb_hid` and
`usb_host`. It decodes input reports as they arrive and polls feature reports
using the hub's `update_interval` (five seconds by default). Sensor platforms
attach to the hub, which keeps USB report decoding shared as more UPS sensors
are added.

The sensor platform exposes UPS values decoded by the shared hub. Some UPS
models provide measurements through feature reports, so the hub polls them at
its configured interval.

```yaml
usb_host:
  max_packet_size: 512

usb_hid:
  - id: ups_hid
    vid: 0x1234
    pid: 0x5678

usb_hid_ups:
  - id: ups
    usb_hid_id: ups_hid
    update_interval: 5s

sensor:
  - platform: usb_hid_ups
    type: battery_percentage
    name: UPS Battery Percentage
    usb_hid_ups_id: ups
  - platform: usb_hid_ups
    type: input_voltage
    name: UPS Input Voltage
    usb_hid_ups_id: ups
  - platform: usb_hid_ups
    type: input_frequency
    name: UPS Input Frequency
    usb_hid_ups_id: ups
  - platform: usb_hid_ups
    type: output_voltage
    name: UPS Output Voltage
    usb_hid_ups_id: ups
  - platform: usb_hid_ups
    type: output_frequency
    name: UPS Output Frequency
    usb_hid_ups_id: ups
  - platform: usb_hid_ups
    type: output_apparent_power
    name: UPS Apparent Power
    usb_hid_ups_id: ups
  - platform: usb_hid_ups
    type: nominal_apparent_power
    name: UPS Nominal Apparent Power
    usb_hid_ups_id: ups
  - platform: usb_hid_ups
    type: output_real_power
    name: UPS Real Power
    usb_hid_ups_id: ups
  - platform: usb_hid_ups
    type: battery_runtime
    name: UPS Battery Runtime
    usb_hid_ups_id: ups
```

The battery sensor reads Battery System `RemainingCapacity` (usage page `0x85`,
usage `0x66`). It treats the raw value as a percentage and clamps readings above
100. This assumes the UPS reports this usage in percent; models that report
capacity in another unit need a capacity-mode conversion.

The input voltage sensor reads Power Device `Input.Voltage` (usage page `0x84`,
usage `0x30`) and applies the HID unit exponent to publish volts.

The input frequency sensor reads Power Device `Input.Frequency` (usage page
`0x84`, usage `0x32`) and applies the descriptor's unit and exponent to publish
hertz.

The output voltage sensor reads Power Device `Output.Voltage` (usage page
`0x84`, output collection `0x1C`, usage `0x30`) and publishes volts.

The output frequency sensor reads Power Device `Output.Frequency` (usage page
`0x84`, output collection `0x1C`, usage `0x32`) and publishes hertz.

`output_apparent_power` reads Power Device `Output.ApparentPower` (usage
`0x33`) in volt-amperes. `nominal_apparent_power` reads
`Flow.ConfigApparentPower` (usage `0x43`) in volt-amperes. `output_real_power`
reads Power Device `Output.ActivePower` (usage `0x34`) in watts. These
correspond to NUT's `ups.power`, `ups.power.nominal`, and `ups.realpower`.

`battery_runtime` reads Battery System `RunTimeToEmpty` (usage page `0x85`,
usage `0x68`) and publishes the descriptor's time unit in seconds.

All sensor types use the same C++ sensor class, report field decoder, and hub
callback. To add another value, add its HID usage, collection scope, and entity
metadata to `SENSOR_TYPES` in `sensor/__init__.py`. The generic sensor registers
that definition with the hub at setup time.
