#include "usb_hid_ups_sensor.h"

namespace esphome::usb_hid_ups {

void USBHIDUPSSensor::setup() {
  this->parent_->register_metric(&this->metric_);
  this->parent_->add_sensor_callback([this](uint8_t metric_id, float value) {
    if (metric_id == this->metric_.id)
      this->publish_state(value);
  });
}

}  // namespace esphome::usb_hid_ups
