#pragma once

#if defined(USE_ESP32_VARIANT_ESP32P4) || defined(USE_ESP32_VARIANT_ESP32S2) || defined(USE_ESP32_VARIANT_ESP32S3) || \
    defined(USE_ESP32_VARIANT_ESP32S31) || defined(USE_ESP32_VARIANT_ESP32H4)

#include "esphome/components/usb_host/usb_host.h"
#include <array>
#include <atomic>
#include <functional>
#include <vector>

namespace esphome::usb_hid {

ESPHOME_LOG_TAG(TAG, "usb_hid");

static constexpr uint8_t USB_INTERFACE_DESCRIPTOR_TYPE = 0x04;
static constexpr uint8_t HID_CLASS = 0x03;
static constexpr uint8_t HID_DESCRIPTOR_TYPE = 0x21;
static constexpr uint8_t HID_REPORT_DESCRIPTOR_TYPE = 0x22;
static constexpr uint8_t HID_GET_REPORT_DESCRIPTOR = 0x06;
static constexpr uint8_t HID_GET_REPORT = 0x01;
static constexpr uint8_t HID_SET_REPORT = 0x09;
static constexpr uint8_t HID_REQUEST_TYPE_CLASS_INTERFACE_IN =
    usb_host::USB_DIR_IN | usb_host::USB_TYPE_CLASS | usb_host::USB_RECIP_INTERFACE;
static constexpr uint8_t HID_REQUEST_TYPE_CLASS_INTERFACE_OUT =
    usb_host::USB_TYPE_CLASS | usb_host::USB_RECIP_INTERFACE;
static constexpr uint8_t HID_REQUEST_TYPE_STANDARD_INTERFACE_IN =
    usb_host::USB_DIR_IN | usb_host::USB_TYPE_STANDARD | usb_host::USB_RECIP_INTERFACE;
static constexpr size_t MAX_REPORT_DESCRIPTOR_SIZE = 4096;
static constexpr size_t MAX_CONTROL_REPORT_SIZE = usb_host::USB_MAX_PACKET_SIZE - usb_host::SETUP_PACKET_SIZE;

struct HIDReport {
  std::array<uint8_t, usb_host::USB_MAX_PACKET_SIZE> data{};
  uint16_t length{0};

  void release() {}
};

/// Generic USB HID host client. Callbacks run from the ESPHome loop, not the USB task.
class USBHIDComponent final : public usb_host::USBClient {
 public:
  USBHIDComponent(uint16_t vid, uint16_t pid) : usb_host::USBClient(vid, pid) {}

  void setup() override;
  void loop() override;
  void dump_config() override;
  void set_interface_number(uint8_t interface_number) { this->interface_number_ = interface_number; }

  /// Called once when the selected interface's report descriptor has been received.
  template<typename F> void add_report_descriptor_callback(F &&callback) {
    this->report_descriptor_callbacks_.add(std::forward<F>(callback));
  }
  /// Called for each input report. The data is valid only for the duration of the callback.
  template<typename F> void add_input_report_callback(F &&callback) {
    this->input_report_callbacks_.add(std::forward<F>(callback));
  }

  /// Send an output report through Interrupt OUT when declared, or SET_REPORT otherwise. Features use SET_REPORT.
  /// report_type is 2 (output) or 3 (feature).
  bool set_report(uint8_t report_type, uint8_t report_id, const uint8_t *data, size_t length);
  /// Request an input, output, or feature report. The callback runs from the ESPHome loop.
  bool get_report(uint8_t report_type, uint8_t report_id, size_t max_length,
                  std::function<void(bool, const uint8_t *, size_t)> callback);

 protected:
  void on_connected() override;
  void on_disconnected() override;
  bool reports_connection_itself() const override { return true; }

  bool start_input_();
  bool request_report_descriptor_();
  static void report_descriptor_transfer_callback_(usb_transfer_t *transfer);
  void on_input_transfer_(const usb_host::TransferStatus &status);
  bool find_interface_();

  const usb_ep_desc_t *in_endpoint_{nullptr};
  const usb_ep_desc_t *out_endpoint_{nullptr};
  std::atomic<uint8_t> report_descriptor_ready_{0};
  std::atomic<uint8_t> report_descriptor_error_{0};
  std::atomic<uint8_t> get_report_ready_{0};
  std::array<uint8_t, MAX_REPORT_DESCRIPTOR_SIZE> report_descriptor_{};
  std::array<uint8_t, MAX_CONTROL_REPORT_SIZE> get_report_data_{};
  esphome::LockFreeQueue<HIDReport, 5> report_queue_;
  esphome::EventPool<HIDReport, 4> report_pool_;
  LazyCallbackManager<void(const uint8_t *, size_t)> report_descriptor_callbacks_{};
  LazyCallbackManager<void(const uint8_t *, size_t)> input_report_callbacks_{};
  std::function<void(bool, const uint8_t *, size_t)> get_report_callback_{};
  uint16_t report_descriptor_length_{0};
  uint16_t expected_report_descriptor_length_{0};
  uint16_t get_report_length_{0};
  uint8_t interface_number_{0};
  bool input_started_{false};
  bool interface_claimed_{false};
  bool get_report_in_flight_{false};
  bool get_report_success_{false};
};

}  // namespace esphome::usb_hid

#endif  // supported ESP32 USB host variants
