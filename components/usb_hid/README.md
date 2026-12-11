# usb_hid

Generic USB HID host support built on ESPHome's `usb_host` component. It
selects one HID interface, reads its report descriptor, streams interrupt input
reports, and supports HID `GET_REPORT` and `SET_REPORT` requests. Output reports
use the interface's Interrupt OUT endpoint when present. It
does not interpret usages; keyboard and UPS components should decode the
report descriptor and reports for their device class.

```yaml
usb_host:
  max_packet_size: 512

usb_hid:
  - id: hid_device
    vid: 0x1234
    pid: 0x5678
    interface: 0
```

HID report descriptors use a dedicated transfer buffer sized to the descriptor,
so `max_packet_size` does not need to be increased for a large descriptor. This
setting controls the shared USB transfer buffers used for input and output
reports. Choose one of the values supported by `usb_host` that can hold the
device's endpoint reports.

The C++ API provides callbacks for the report descriptor and input reports.
Report callbacks run from the ESPHome loop, and their data pointer is valid only
for the duration of the callback. `get_report()` supports input, output, and
feature control requests; `set_report()` sends output or feature reports. Each
`usb_hid` entry claims one HID interface. Multiple entries may target the same
VID/PID when they select different interface numbers, which is useful for
composite devices such as Logitech Unifying receivers.
