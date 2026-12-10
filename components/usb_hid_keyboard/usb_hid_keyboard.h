#pragma once

#include "esphome/components/usb_hid/usb_hid.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace esphome::usb_hid_keyboard {

/// Fires with the USB HID keyboard usage ID when a key transitions to pressed.
class USBHIDKeyboardComponent final : public Component, public Parented<usb_hid::USBHIDComponent> {
 public:
  void setup() override;
  void dump_config() override;

  template<typename F> void add_on_key_press_callback(F &&callback) {
    this->key_press_callbacks_.add(std::forward<F>(callback));
  }
  template<typename F> void add_on_key_release_callback(F &&callback) {
    this->key_release_callbacks_.add(std::forward<F>(callback));
  }

  /// Report callbacks are invoked from the ESPHome loop, so parsing is safe here.
  void process_report_descriptor(const uint8_t *data, size_t length);
  void process_input_report(const uint8_t *data, size_t length);

 protected:
  LazyCallbackManager<void(uint8_t)> key_press_callbacks_{};
  LazyCallbackManager<void(uint8_t)> key_release_callbacks_{};
  std::array<uint8_t, 16> key_report_ids_{};
  std::array<bool, 256> previous_keys_{};
  uint8_t key_report_id_count_{0};
  bool has_report_ids_{false};
};

}  // namespace esphome::usb_hid_keyboard
