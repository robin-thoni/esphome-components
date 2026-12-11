#pragma once

#include "esphome/components/usb_hid/usb_hid.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace esphome::usb_hid_ups {

/// Shared UPS hub. It decodes standard HID UPS values and exposes them to platforms.
class USBHIDUPSComponent final : public PollingComponent, public Parented<usb_hid::USBHIDComponent> {
 public:
  struct MetricDefinition {
    uint8_t id;
    uint16_t usage_page;
    uint16_t usage;
    uint16_t collection_usage_page;
    uint16_t collection_usage;
    float maximum;
  };

 protected:
  struct Field {
    uint16_t bit_offset;
    uint8_t report_id;
    uint8_t report_size;
    uint8_t metric_id;
    int8_t exponent{0};
  };

 public:
  void setup() override;
  void update() override;
  void dump_config() override;
  template<typename F> void add_sensor_callback(F &&callback) {
    this->sensor_callbacks_.add(std::forward<F>(callback));
  }
  void register_metric(const MetricDefinition *definition);
  void process_report_descriptor(const uint8_t *data, size_t length);
  void process_input_report(const uint8_t *data, size_t length);

 protected:
  void process_feature_report(uint8_t report_id, const uint8_t *data, size_t length);
  void poll_feature_reports_();
  void publish_report_fields_(const std::vector<Field> &fields, uint8_t report_id, const uint8_t *data, size_t length,
                              size_t data_offset);

  std::vector<Field> input_fields_{};
  std::vector<Field> feature_fields_{};
  std::vector<const MetricDefinition *> metrics_{};
  std::array<uint16_t, 256> feature_report_lengths_{};
  LazyCallbackManager<void(uint8_t, float)> sensor_callbacks_{};
  bool has_report_ids_{false};
  bool feature_report_in_flight_{false};
  uint16_t next_feature_report_id_{0};
};

}  // namespace esphome::usb_hid_ups
