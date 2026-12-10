#include "usb_hid_key_binary_sensor.h"

namespace esphome::usb_hid_keyboard {

void USBHIDKeyBinarySensor::setup() {
  this->publish_state(false);
  this->parent_->add_on_key_state_callback([this](uint32_t key_id, bool pressed) {
    if (key_id == this->key_id_)
      this->publish_state(pressed);
  });
}

}  // namespace esphome::usb_hid_keyboard
