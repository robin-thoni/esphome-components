# usb_hid_keyboard

Detects key presses from boot-compatible USB HID keyboard input reports and
fires `on_key_press` / `on_key_release` with the USB HID Keyboard/Keypad usage
ID (`uint8_t`). Modifier keys use usages `0xE0` through `0xE7`.

Consumer Control usages such as play/pause and volume are exposed separately
through `on_media_key_press` / `on_media_key_release` with the Consumer usage ID
(`uint16_t`). Common values include Play/Pause `0x00CD`, Mute `0x00E2`, Volume
Increment `0x00E9`, and Volume Decrement `0x00EA`. Non-boot keyboard layouts
such as NKRO are not decoded yet.

Binary sensors can track a key's pressed state. `key` uses a page-qualified HID
usage ID encoded as `(usage_page << 16) | usage`: keyboard A is `0x00070004`,
Left Shift is `0x000700E1`, and Consumer Control Play/Pause is `0x000C00CD`.

Standard keyboard indicator outputs can be controlled as on/off lights. Each
light shares the keyboard's output report, so changing one indicator preserves
the requested state of the others. Supported indicators are `num_lock`,
`caps_lock`, `scroll_lock`, `compose`, and `kana`; the selected indicator must
be present in the keyboard's HID output report descriptor. These lights control
the keyboard outputs; they do not track lock state maintained by another host
or automatically toggle when the corresponding key is pressed.

```yaml
usb_hid:
  - id: keyboard_hid
    vid: 0x046D
    pid: 0xC52B
    interface: 0
  - id: keyboard_media_hid
    vid: 0x046D
    pid: 0xC52B
    interface: 1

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
  - id: keyboard_media
    usb_hid_id: keyboard_media_hid
    on_media_key_press:
      - logger.log:
          format: "HID media key pressed: 0x%04X"
          args: [key]
    on_media_key_release:
      - logger.log:
          format: "HID media key released: 0x%04X"
          args: [key]

binary_sensor:
  - platform: usb_hid_keyboard
    usb_hid_keyboard_id: keyboard
    key: 0x00070004
    name: "Keyboard A pressed"
  - platform: usb_hid_keyboard
    usb_hid_keyboard_id: keyboard_media
    key: 0x000C00CD
    name: "Play/Pause pressed"

light:
  - platform: usb_hid_keyboard
    usb_hid_keyboard_id: keyboard
    indicator: caps_lock
    name: "Keyboard Caps Lock indicator"
  - platform: usb_hid_keyboard
    usb_hid_keyboard_id: keyboard
    indicator: num_lock
    name: "Keyboard Num Lock indicator"
```
