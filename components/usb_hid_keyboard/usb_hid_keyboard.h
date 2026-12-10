#pragma once

#include "esphome/components/usb_hid/usb_hid.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace esphome::usb_hid_keyboard {

class USBHIDKeyTrigger final : public Trigger<uint8_t> {};
class USBHIDMediaKeyTrigger final : public Trigger<uint16_t> {};

/// Fires with the USB HID keyboard usage ID when a key transitions to pressed.
class USBHIDKeyboardComponent final : public Component, public Parented<usb_hid::USBHIDComponent> {
 public:
  void setup() override;
  void dump_config() override;
  void set_indicator_state(uint8_t usage, bool on);

  void register_key_press_trigger(USBHIDKeyTrigger *trigger) { this->register_key_trigger_(trigger, true); }
  void register_key_release_trigger(USBHIDKeyTrigger *trigger) { this->register_key_trigger_(trigger, false); }
  void register_media_key_press_trigger(USBHIDMediaKeyTrigger *trigger) {
    this->register_media_key_trigger_(trigger, true);
  }
  void register_media_key_release_trigger(USBHIDMediaKeyTrigger *trigger) {
    this->register_media_key_trigger_(trigger, false);
  }
  template<typename F> void add_on_key_state_callback(F &&callback) {
    this->key_state_callbacks_.add(std::forward<F>(callback));
  }

  /// Report callbacks are invoked from the ESPHome loop, so parsing is safe here.
  void process_report_descriptor(const uint8_t *data, size_t length);
  void process_input_report(const uint8_t *data, size_t length);

 protected:
  void register_key_trigger_(USBHIDKeyTrigger *trigger, bool pressed);
  void register_media_key_trigger_(USBHIDMediaKeyTrigger *trigger, bool pressed);

  struct ConsumerInputField {
    std::array<uint16_t, 16> usages{};
    uint16_t bit_offset{0};
    uint16_t report_size{0};
    uint16_t report_count{0};
    uint16_t usage_min{0};
    uint16_t usage_max{0};
    uint8_t report_id{0};
    uint8_t usage_count{0};
    bool variable{false};
  };
  struct ActiveConsumerKey {
    uint16_t usage{0};
    uint8_t report_id{0};
  };
  struct IndicatorOutputField {
    uint16_t bit_offset{0};
    uint16_t report_size{0};
    uint8_t usage{0};
    uint8_t report_id{0};
  };

  void process_keyboard_report_(const uint8_t *data, size_t length);
  void process_consumer_report_(uint8_t report_id, const uint8_t *data, size_t length);
  void write_indicator_reports_();
  bool has_indicator_field_(uint8_t usage) const;
  bool is_keyboard_report_(uint8_t report_id) const;
  bool is_consumer_report_(uint8_t report_id) const;

  LazyCallbackManager<void(uint32_t, bool)> key_state_callbacks_{};
  std::vector<ConsumerInputField> consumer_input_fields_{};
  std::vector<IndicatorOutputField> indicator_output_fields_{};
  std::array<uint16_t, 256> output_report_bit_lengths_{};
  std::array<bool, 256> output_report_has_unsupported_fields_{};
  std::array<bool, 6> indicator_states_{};
  std::array<bool, 6> indicator_state_known_{};
  std::array<bool, 6> indicator_warning_logged_{};
  std::array<ActiveConsumerKey, 32> previous_consumer_keys_{};
  std::array<uint8_t, 16> key_report_ids_{};
  std::array<bool, 256> previous_keys_{};
  uint8_t key_report_id_count_{0};
  uint8_t previous_consumer_key_count_{0};
  bool has_report_ids_{false};
  bool indicator_descriptor_ready_{false};
  bool indicator_update_pending_{false};
};

}  // namespace esphome::usb_hid_keyboard
