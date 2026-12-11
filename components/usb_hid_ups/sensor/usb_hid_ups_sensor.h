#pragma once

#include "esphome/components/sensor/sensor.h"
#include "esphome/components/usb_hid_ups/usb_hid_ups.h"
#include "esphome/core/component.h"

namespace esphome::usb_hid_ups {

class USBHIDUPSSensor final : public sensor::Sensor,
                              public Component,
                              public Parented<USBHIDUPSComponent> {
 public:
  void set_metric_id(uint8_t metric_id) { this->metric_.id = metric_id; }
  void set_usage_page(uint16_t usage_page) { this->metric_.usage_page = usage_page; }
  void set_usage(uint16_t usage) { this->metric_.usage = usage; }
  void set_collection_usage_page(uint16_t usage_page) { this->metric_.collection_usage_page = usage_page; }
  void set_collection_usage(uint16_t usage) { this->metric_.collection_usage = usage; }
  void set_maximum(float maximum) { this->metric_.maximum = maximum; }
  void setup() override;

 protected:
  USBHIDUPSComponent::MetricDefinition metric_{};
};

}  // namespace esphome::usb_hid_ups
