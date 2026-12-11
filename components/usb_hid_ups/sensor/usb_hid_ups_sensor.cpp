#include "usb_hid_ups_sensor.h"

namespace esphome::usb_hid_ups {

void USBHIDUPSSensor::setup() {
  this->parent_->add_sensor_callback([this](USBHIDUPSSensorMetric metric, float value) {
    if (metric == this->metric_)
      this->publish_state(value);
  });
}

}  // namespace esphome::usb_hid_ups
