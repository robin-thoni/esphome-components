#pragma once

#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/usb_hid_keyboard/usb_hid_keyboard.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include <cstdint>

namespace esphome::usb_hid_keyboard {

class USBHIDKeyBinarySensor final : public Component, public binary_sensor::BinarySensor,
                                    public Parented<USBHIDKeyboardComponent> {
 public:
  void setup() override;

  void set_key_id(uint32_t key_id) { this->key_id_ = key_id; }

 protected:
  uint32_t key_id_{0};
};

}  // namespace esphome::usb_hid_keyboard
