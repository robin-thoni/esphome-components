#include "usb_hid_keyboard.h"
#include "esphome/core/log.h"

namespace esphome::usb_hid_keyboard {

static constexpr uint16_t HID_USAGE_PAGE_KEYBOARD = 0x07;
static constexpr size_t BOOT_KEYBOARD_REPORT_SIZE = 8;

ESPHOME_LOG_TAG(TAG, "usb_hid_keyboard");

void USBHIDKeyboardComponent::setup() {
  auto *parent = this->parent_;
  parent->add_report_descriptor_callback([this](const uint8_t *data, size_t length) {
    this->process_report_descriptor(data, length);
  });
  parent->add_input_report_callback([this](const uint8_t *data, size_t length) {
    this->process_input_report(data, length);
  });
}

void USBHIDKeyboardComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "USB HID Keyboard\n  Parent: %s", this->parent_->is_connected() ? "connected" : "disconnected");
}

void USBHIDKeyboardComponent::process_report_descriptor(const uint8_t *data, size_t length) {
  this->has_report_ids_ = false;
  this->key_report_id_count_ = 0;
  this->previous_keys_.fill(false);
  uint16_t usage_page = 0;
  uint8_t report_id = 0;
  size_t offset = 0;

  while (offset < length) {
    const uint8_t prefix = data[offset++];
    if (prefix == 0xFE) {  // Long item; skip it safely.
      if (offset + 2 > length)
        break;
      const size_t item_length = data[offset];
      offset += 2;
      if (offset + item_length > length)
        break;
      offset += item_length;
      continue;
    }

    const uint8_t size_code = prefix & 0x03;
    const size_t item_size = size_code == 3 ? 4 : size_code;
    const uint8_t item_type = (prefix >> 2) & 0x03;
    const uint8_t item_tag = (prefix >> 4) & 0x0F;
    if (offset + item_size > length)
      break;

    uint32_t value = 0;
    for (size_t byte = 0; byte < item_size; byte++)
      value |= static_cast<uint32_t>(data[offset + byte]) << (8 * byte);
    offset += item_size;

    if (item_type == 0 && item_tag == 8 && usage_page == HID_USAGE_PAGE_KEYBOARD) {  // Input
      bool already_added = false;
      for (uint8_t index = 0; index < this->key_report_id_count_; index++)
        already_added |= this->key_report_ids_[index] == report_id;
      if (!already_added && this->key_report_id_count_ < this->key_report_ids_.size())
        this->key_report_ids_[this->key_report_id_count_++] = report_id;
      continue;
    }
    if (item_type != 1)
      continue;
    if (item_tag == 0) {  // Usage Page
      usage_page = value;
    } else if (item_tag == 8) {  // Report ID
      report_id = value;
      this->has_report_ids_ = true;
    }
  }

  if (this->key_report_id_count_ == 0)
    ESP_LOGW(TAG, "Report descriptor has no keyboard usage page");
  ESP_LOGD(TAG, "Keyboard report descriptor parsed: report IDs=%u, keyboard IDs=%u", this->has_report_ids_,
           this->key_report_id_count_);
}

void USBHIDKeyboardComponent::process_input_report(const uint8_t *data, size_t length) {
  if (data == nullptr || this->key_report_id_count_ == 0)
    return;

  size_t report_offset = 0;
  if (this->has_report_ids_) {
    if (length == 0)
      return;
    const uint8_t report_id = data[0];
    bool is_keyboard_report = false;
    for (uint8_t index = 0; index < this->key_report_id_count_; index++)
      is_keyboard_report |= this->key_report_ids_[index] == report_id;
    if (!is_keyboard_report)
      return;
    report_offset = 1;
  }

  if (length - report_offset < BOOT_KEYBOARD_REPORT_SIZE)
    return;
  const uint8_t *report = data + report_offset;
  std::array<bool, 256> current_keys{};

  for (uint8_t bit = 0; bit < 8; bit++) {
    if (report[0] & (1 << bit))
      current_keys[0xE0 + bit] = true;
  }

  for (size_t index = 2; index < BOOT_KEYBOARD_REPORT_SIZE; index++) {
    const uint8_t key = report[index];
    if (key >= 1 && key <= 3) {
      // HID keyboard rollover/error usages make the report state unreliable.
      return;
    }
    if (key != 0)
      current_keys[key] = true;
  }

  for (size_t key = 0; key < current_keys.size(); key++) {
    if (current_keys[key] && !this->previous_keys_[key]) {
      this->key_press_callbacks_.call(static_cast<uint8_t>(key));
    } else if (!current_keys[key] && this->previous_keys_[key]) {
      this->key_release_callbacks_.call(static_cast<uint8_t>(key));
    }
  }
  this->previous_keys_ = current_keys;
}

}  // namespace esphome::usb_hid_keyboard
