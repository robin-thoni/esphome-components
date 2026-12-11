#if defined(USE_ESP32_VARIANT_ESP32P4) || defined(USE_ESP32_VARIANT_ESP32S2) || defined(USE_ESP32_VARIANT_ESP32S3) || \
    defined(USE_ESP32_VARIANT_ESP32S31) || defined(USE_ESP32_VARIANT_ESP32H4)

#include "usb_hid.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include <algorithm>
#include <cstring>

namespace esphome::usb_hid {

void USBHIDComponent::setup() {
  if (!this->report_pool_.warm()) {
    ESP_LOGE(TAG, "Failed to allocate input report queue");
    this->mark_failed();
    return;
  }
  usb_host::USBClient::setup();
}

void USBHIDComponent::loop() {
  bool had_work = this->process_usb_events_();
  if (this->get_report_ready_.exchange(0, std::memory_order_acquire)) {
    had_work = true;
    auto callback = std::move(this->get_report_callback_);
    this->get_report_in_flight_ = false;
    if (callback != nullptr)
      callback(this->get_report_success_, this->get_report_data_.data(), this->get_report_length_);
  }
  if (this->report_descriptor_error_.exchange(0, std::memory_order_acquire)) {
    had_work = true;
    this->status_set_error(LOG_STR("Could not read HID report descriptor"));
    this->disconnect();
  }
  if (this->report_descriptor_ready_.exchange(0, std::memory_order_acquire)) {
    had_work = true;
    this->report_descriptor_callbacks_.call(this->report_descriptor_.data(), this->report_descriptor_length_);
    if (this->start_input_()) {
      this->report_connected_();
    } else {
      this->status_set_error(LOG_STR("Could not start HID input reports"));
      this->disconnect();
    }
  }

  HIDReport *report;
  while ((report = this->report_queue_.pop()) != nullptr) {
    had_work = true;
    this->input_report_callbacks_.call(report->data.data(), report->length);
    this->report_pool_.release(report);
  }
  if (!had_work)
    this->disable_loop();
}

void USBHIDComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "USB HID\n  Interface: %u", this->interface_number_);
  usb_host::USBClient::dump_config();
}

bool USBHIDComponent::find_interface_() {
  const usb_config_desc_t *config_desc;
  if (usb_host_get_active_config_descriptor(this->device_handle_, &config_desc) != ESP_OK) {
    ESP_LOGE(TAG, "Could not read active configuration descriptor");
    return false;
  }

  int interface_offset = 0;
  for (uint8_t index = 0; index < config_desc->bNumInterfaces; index++) {
    const auto *interface_desc = usb_parse_interface_descriptor(config_desc, index, 0, &interface_offset);
    if (interface_desc == nullptr)
      break;
    if (interface_desc->bInterfaceNumber != this->interface_number_)
      continue;

    // The HID class descriptor precedes endpoint descriptors and states the report descriptor size. Some UPSes
    // (including MGE/Eaton devices) leave bInterfaceClass as 0 while still providing a valid HID descriptor.
    const auto *raw_descriptor = reinterpret_cast<const uint8_t *>(interface_desc);
    const auto *config_start = reinterpret_cast<const uint8_t *>(config_desc);
    size_t descriptor_offset = raw_descriptor - config_start + interface_desc->bLength;
    bool hid_descriptor_found = false;
    while (descriptor_offset + 2 <= config_desc->wTotalLength &&
           config_start[descriptor_offset + 1] != USB_INTERFACE_DESCRIPTOR_TYPE) {
      const uint8_t descriptor_length = config_start[descriptor_offset];
      if (descriptor_length < 2 || descriptor_offset + descriptor_length > config_desc->wTotalLength)
        break;
      if (config_start[descriptor_offset + 1] == HID_DESCRIPTOR_TYPE && descriptor_length >= 9) {
        hid_descriptor_found = true;
        const uint8_t descriptor_count = config_start[descriptor_offset + 5];
        for (uint8_t descriptor_index = 0; descriptor_index < descriptor_count; descriptor_index++) {
          const size_t entry_offset = descriptor_offset + 6 + descriptor_index * 3;
          if (entry_offset + 3 > descriptor_offset + descriptor_length)
            break;
          if (config_start[entry_offset] == HID_REPORT_DESCRIPTOR_TYPE) {
            this->expected_report_descriptor_length_ =
                config_start[entry_offset + 1] | (static_cast<uint16_t>(config_start[entry_offset + 2]) << 8);
            break;
          }
        }
      }
      descriptor_offset += descriptor_length;
    }

    if (!hid_descriptor_found || this->expected_report_descriptor_length_ == 0)
      continue;
    if (interface_desc->bInterfaceClass != HID_CLASS)
      ESP_LOGD(TAG, "Using HID descriptor on interface %u with interface class 0x%02X",
               interface_desc->bInterfaceNumber, interface_desc->bInterfaceClass);

    int endpoint_offset = interface_offset;
    for (uint8_t endpoint_index = 0; endpoint_index < interface_desc->bNumEndpoints; endpoint_index++) {
      const auto *endpoint = usb_parse_endpoint_descriptor_by_index(
          interface_desc, endpoint_index, config_desc->wTotalLength, &endpoint_offset);
      if (endpoint == nullptr)
        return false;
      if ((endpoint->bmAttributes & 0x03) != 0x03)
        continue;
      if (endpoint->bEndpointAddress & usb_host::USB_DIR_IN)
        this->in_endpoint_ = endpoint;
      else
        this->out_endpoint_ = endpoint;
    }
    return this->in_endpoint_ != nullptr && this->expected_report_descriptor_length_ > 0;
  }
  ESP_LOGE(TAG, "No HID interface %u with an interrupt IN endpoint found", this->interface_number_);
  return false;
}

void USBHIDComponent::on_connected() {
  if (!this->find_interface_()) {
    this->status_set_error(LOG_STR("No usable HID interface"));
    this->disconnect();
    return;
  }

  const auto err = usb_host_interface_claim(this->handle_, this->device_handle_, this->interface_number_, 0);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Could not claim HID interface %u: %s", this->interface_number_, esp_err_to_name(err));
    this->status_set_error(LOG_STR("Could not claim HID interface"));
    this->disconnect();
    return;
  }
  this->interface_claimed_ = true;

  if (this->expected_report_descriptor_length_ > MAX_REPORT_DESCRIPTOR_SIZE) {
    ESP_LOGE(TAG, "HID report descriptor is %u bytes; maximum supported size is %zu",
             this->expected_report_descriptor_length_, MAX_REPORT_DESCRIPTOR_SIZE);
    this->status_set_error(LOG_STR("HID report descriptor exceeds supported size"));
    this->disconnect();
    return;
  }
  if (!this->request_report_descriptor_()) {
    ESP_LOGE(TAG, "Could not submit HID report descriptor request");
    this->status_set_error(LOG_STR("Could not read HID report descriptor"));
    this->disconnect();
  }
}

bool USBHIDComponent::request_report_descriptor_() {
  const size_t transfer_size = this->expected_report_descriptor_length_ + usb_host::SETUP_PACKET_SIZE;
  usb_transfer_t *transfer = nullptr;
  if (usb_host_transfer_alloc(transfer_size, 0, &transfer) != ESP_OK) {
    ESP_LOGE(TAG, "Could not allocate %zu-byte HID descriptor transfer", transfer_size);
    return false;
  }

  auto *setup = transfer->data_buffer;
  setup[0] = HID_REQUEST_TYPE_STANDARD_INTERFACE_IN;
  setup[1] = HID_GET_REPORT_DESCRIPTOR;
  setup[2] = 0;
  setup[3] = HID_REPORT_DESCRIPTOR_TYPE;
  setup[4] = this->interface_number_;
  setup[5] = 0;
  setup[6] = static_cast<uint8_t>(this->expected_report_descriptor_length_ & 0xFF);
  setup[7] = static_cast<uint8_t>(this->expected_report_descriptor_length_ >> 8);
  transfer->device_handle = this->device_handle_;
  transfer->bEndpointAddress = usb_host::USB_DIR_IN;
  transfer->num_bytes = transfer_size;
  transfer->context = this;
  transfer->callback = &USBHIDComponent::report_descriptor_transfer_callback_;

  if (usb_host_transfer_submit_control(this->handle_, transfer) != ESP_OK) {
    usb_host_transfer_free(transfer);
    return false;
  }
  return true;
}

void USBHIDComponent::report_descriptor_transfer_callback_(usb_transfer_t *transfer) {
  auto *self = static_cast<USBHIDComponent *>(transfer->context);
  const bool success = transfer->status == USB_TRANSFER_STATUS_COMPLETED &&
                       transfer->actual_num_bytes == transfer->num_bytes;
  const size_t data_length = success ? transfer->actual_num_bytes - usb_host::SETUP_PACKET_SIZE : 0;
  if (success && data_length == self->expected_report_descriptor_length_) {
    memcpy(self->report_descriptor_.data(), transfer->data_buffer + usb_host::SETUP_PACKET_SIZE, data_length);
    self->report_descriptor_length_ = data_length;
    self->report_descriptor_ready_.store(1, std::memory_order_release);
  } else {
    ESP_LOGW(TAG, "Failed to read HID report descriptor (received %zu of %u bytes)", data_length,
             self->expected_report_descriptor_length_);
    self->report_descriptor_error_.store(1, std::memory_order_release);
  }
  usb_host_transfer_free(transfer);
  self->enable_loop_soon_any_context();
  App.wake_loop_threadsafe();
}

bool USBHIDComponent::start_input_() {
  if (this->in_endpoint_ == nullptr || this->input_started_)
    return false;
  auto *endpoint = const_cast<usb_ep_desc_t *>(this->in_endpoint_);
  const uint16_t packet_size = std::min<uint16_t>(endpoint->wMaxPacketSize, usb_host::USB_MAX_PACKET_SIZE);
  if (endpoint->wMaxPacketSize > packet_size)
    endpoint->wMaxPacketSize = packet_size;
  this->input_started_ = true;
  if (!this->transfer_in(endpoint->bEndpointAddress, [this](const usb_host::TransferStatus &status) {
        this->on_input_transfer_(status);
      }, packet_size)) {
    this->input_started_ = false;
    ESP_LOGW(TAG, "Could not submit HID input transfer");
    return false;
  }
  return true;
}

void USBHIDComponent::on_input_transfer_(const usb_host::TransferStatus &status) {
  if (status.success && status.data_len > 0) {
    auto *report = this->report_pool_.allocate();
    if (report == nullptr) {
      ESP_LOGW(TAG, "HID input report queue is full; report dropped");
    } else {
      report->length = std::min(status.data_len, report->data.size());
      memcpy(report->data.data(), status.data, report->length);
      if (!this->report_queue_.push(report)) {
        this->report_pool_.release(report);
        ESP_LOGW(TAG, "HID input report queue is full; report dropped");
      } else {
        this->enable_loop_soon_any_context();
        App.wake_loop_threadsafe();
      }
    }
  }
  if (!status.success)
    return;
  // Re-arm in the USB task context to minimize input latency. A successful zero-length
  // interrupt transfer still needs to be re-armed.
  if (!this->transfer_in(status.endpoint, [this](const usb_host::TransferStatus &next_status) {
        this->on_input_transfer_(next_status);
      }, this->in_endpoint_->wMaxPacketSize)) {
    ESP_LOGW(TAG, "Could not re-submit HID input transfer");
  }
}

bool USBHIDComponent::set_report(uint8_t report_type, uint8_t report_id, const uint8_t *data, size_t length) {
  if (!this->is_connected() || (report_type != 2 && report_type != 3))
    return false;
  if (length > 0 && data == nullptr)
    return false;
  std::vector<uint8_t> payload;
  if (length > 0)
    payload.assign(data, data + length);
  if (report_type == 2 && this->out_endpoint_ != nullptr) {
    if (report_id != 0)
      payload.insert(payload.begin(), report_id);
    const uint16_t max_packet_size = std::min<uint16_t>(this->out_endpoint_->wMaxPacketSize,
                                                        usb_host::USB_MAX_PACKET_SIZE);
    if (payload.size() > max_packet_size)
      return false;
    return this->transfer_out(this->out_endpoint_->bEndpointAddress,
                              [](const usb_host::TransferStatus &status) {
                                if (!status.success)
                                  ESP_LOGW(TAG, "HID interrupt OUT report failed");
                              },
                              payload.data(), static_cast<uint16_t>(payload.size()));
  }
  if (length > usb_host::USB_MAX_PACKET_SIZE - usb_host::SETUP_PACKET_SIZE)
    return false;
  return this->control_transfer(HID_REQUEST_TYPE_CLASS_INTERFACE_OUT, HID_SET_REPORT,
                                static_cast<uint16_t>((report_type << 8) | report_id), this->interface_number_,
                                [](const usb_host::TransferStatus &status) {
                                  if (!status.success)
                                    ESP_LOGW(TAG, "HID SET_REPORT failed");
                                },
                                payload);
}

bool USBHIDComponent::get_report(uint8_t report_type, uint8_t report_id, size_t max_length,
                                 std::function<void(bool, const uint8_t *, size_t)> callback) {
  if (!this->is_connected() || this->get_report_in_flight_ || report_type < 1 || report_type > 3 || max_length == 0 ||
      max_length > this->get_report_data_.size() || callback == nullptr)
    return false;
  this->get_report_callback_ = std::move(callback);
  this->get_report_length_ = 0;
  this->get_report_success_ = false;
  this->get_report_in_flight_ = true;
  const std::vector<uint8_t> request_data(max_length);
  if (!this->control_transfer(
          HID_REQUEST_TYPE_CLASS_INTERFACE_IN, HID_GET_REPORT,
          static_cast<uint16_t>((report_type << 8) | report_id), this->interface_number_,
          [this, max_length](const usb_host::TransferStatus &status) {
            this->get_report_success_ = status.success && status.data_len >= usb_host::SETUP_PACKET_SIZE;
            if (this->get_report_success_) {
              const size_t length = std::min(status.data_len - usb_host::SETUP_PACKET_SIZE, max_length);
              memcpy(this->get_report_data_.data(), status.data + usb_host::SETUP_PACKET_SIZE, length);
              this->get_report_length_ = length;
            }
            this->get_report_ready_.store(1, std::memory_order_release);
            this->enable_loop_soon_any_context();
            App.wake_loop_threadsafe();
          },
          request_data)) {
    this->get_report_in_flight_ = false;
    this->get_report_callback_ = {};
    return false;
  }
  return true;
}

void USBHIDComponent::on_disconnected() {
  if (this->in_endpoint_ != nullptr) {
    usb_host_endpoint_halt(this->device_handle_, this->in_endpoint_->bEndpointAddress);
    usb_host_endpoint_flush(this->device_handle_, this->in_endpoint_->bEndpointAddress);
  }
  if (this->out_endpoint_ != nullptr) {
    usb_host_endpoint_halt(this->device_handle_, this->out_endpoint_->bEndpointAddress);
    usb_host_endpoint_flush(this->device_handle_, this->out_endpoint_->bEndpointAddress);
  }
  if (this->interface_claimed_) {
    usb_host_interface_release(this->handle_, this->device_handle_, this->interface_number_);
    this->interface_claimed_ = false;
  }
  this->in_endpoint_ = nullptr;
  this->out_endpoint_ = nullptr;
  this->input_started_ = false;
  this->report_descriptor_length_ = 0;
  this->expected_report_descriptor_length_ = 0;
  this->report_descriptor_ready_.store(0);
  this->report_descriptor_error_.store(0);
  this->get_report_ready_.store(0);
  this->get_report_in_flight_ = false;
  this->get_report_callback_ = {};
  HIDReport *report;
  while ((report = this->report_queue_.pop()) != nullptr)
    this->report_pool_.release(report);
  usb_host::USBClient::on_disconnected();
}

}  // namespace esphome::usb_hid

#endif  // supported ESP32 USB host variants
