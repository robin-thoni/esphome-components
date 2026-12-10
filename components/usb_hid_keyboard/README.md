# usb_hid_keyboard

Detects key presses from boot-compatible USB HID keyboard input reports and
fires `on_key_press` and `on_key_release` with the USB HID Keyboard/Keypad usage ID (`uint8_t`). Modifier
keys are reported with usages `0xE0` through `0xE7`. Input reports with
non-boot layouts such as NKRO are not decoded yet.

```yaml
usb_hid:
  - id: keyboard_hid
    vid: 0x1234
    pid: 0x5678
    interface: 0

usb_hid_keyboard:
  - id: keyboard
    usb_hid_id: keyboard_hid
    on_key_press:
      - logger.log:
          format: "HID key pressed: 0x%02X"
          args: [key]
    on_key_release:
      - logger.log:
          format: "HID key released: 0x%02X"
          args: [key]
```
