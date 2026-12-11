#pragma once

#include "esphome/components/sensor/sensor.h"
#include "esphome/components/usb_hid_ups/usb_hid_ups.h"
#include "esphome/core/component.h"

namespace esphome::usb_hid_ups {

class USBHIDUPSSensor final : public sensor::Sensor,
                              public Component,
                              public Parented<USBHIDUPSComponent> {
 public:
  void set_metric(USBHIDUPSSensorMetric metric) { this->metric_ = metric; }
  void setup() override;

 protected:
  USBHIDUPSSensorMetric metric_{USBHIDUPSSensorMetric::BATTERY_PERCENTAGE};
};

}  // namespace esphome::usb_hid_ups
