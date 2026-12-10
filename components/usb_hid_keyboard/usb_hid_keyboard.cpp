#include "usb_hid_keyboard.h"
#include "esphome/core/log.h"
#include <algorithm>

namespace esphome::usb_hid_keyboard {

static constexpr uint16_t HID_USAGE_PAGE_KEYBOARD = 0x07;
static constexpr uint16_t HID_USAGE_PAGE_CONSUMER = 0x0C;
static constexpr uint32_t HID_USAGE_PAGE_SHIFT = 16;
static constexpr uint8_t HID_MAIN_ITEM_INPUT = 8;
static constexpr uint8_t HID_MAIN_ITEM_OUTPUT = 9;
static constexpr uint8_t HID_MAIN_ITEM_FEATURE = 11;
static constexpr size_t BOOT_KEYBOARD_REPORT_SIZE = 8;
static constexpr size_t MAX_MEDIA_KEYS_PER_REPORT = 32;
static constexpr size_t MAX_CONSUMER_INPUT_FIELDS = 32;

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

void USBHIDKeyboardComponent::register_key_trigger_(USBHIDKeyTrigger *trigger, bool pressed) {
  this->add_on_key_state_callback([trigger, pressed](uint32_t key_id, bool key_pressed) {
    if ((key_id >> HID_USAGE_PAGE_SHIFT) == HID_USAGE_PAGE_KEYBOARD && key_pressed == pressed)
      trigger->trigger(static_cast<uint8_t>(key_id));
  });
}

void USBHIDKeyboardComponent::register_media_key_trigger_(USBHIDMediaKeyTrigger *trigger, bool pressed) {
  this->add_on_key_state_callback([trigger, pressed](uint32_t key_id, bool key_pressed) {
    if ((key_id >> HID_USAGE_PAGE_SHIFT) == HID_USAGE_PAGE_CONSUMER && key_pressed == pressed)
      trigger->trigger(static_cast<uint16_t>(key_id));
  });
}

void USBHIDKeyboardComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "USB HID Keyboard\n  Parent: %s\n  Consumer fields: %zu",
                this->parent_->is_connected() ? "connected" : "disconnected", this->consumer_input_fields_.size());
}

void USBHIDKeyboardComponent::process_report_descriptor(const uint8_t *data, size_t length) {
  struct GlobalState {
    uint32_t usage_page{0};
    uint32_t report_size{0};
    uint32_t report_count{0};
    uint8_t report_id{0};
  };

  this->has_report_ids_ = false;
  this->key_report_id_count_ = 0;
  this->previous_keys_.fill(false);
  this->previous_consumer_key_count_ = 0;
  this->consumer_input_fields_.clear();
  std::array<uint16_t, 256> report_bit_offsets{};
  std::array<uint16_t, 16> local_usages{};
  uint8_t local_usage_count = 0;
  uint16_t local_usage_min = 0;
  uint16_t local_usage_max = 0;
  GlobalState global{};
  std::array<GlobalState, 8> global_stack{};
  uint8_t global_stack_size = 0;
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

    if (item_type == 1) {  // Global items
      switch (item_tag) {
        case 0:  // Usage Page
          global.usage_page = value & 0xFFFF;
          break;
        case 7:  // Report Size
          global.report_size = value;
          break;
        case 8:  // Report ID
          global.report_id = value & 0xFF;
          this->has_report_ids_ = true;
          break;
        case 9:  // Report Count
          global.report_count = value;
          break;
        case 10:  // Push
          if (global_stack_size < global_stack.size())
            global_stack[global_stack_size++] = global;
          break;
        case 11:  // Pop
          if (global_stack_size > 0)
            global = global_stack[--global_stack_size];
          break;
        default:
          break;
      }
      continue;
    }

    if (item_type == 2) {  // Local items
      const uint16_t usage = value & 0xFFFF;
      switch (item_tag) {
        case 0:  // Usage
          if (local_usage_count < local_usages.size())
            local_usages[local_usage_count++] = usage;
          break;
        case 1:  // Usage Minimum
          local_usage_min = usage;
          break;
        case 2:  // Usage Maximum
          local_usage_max = usage;
          break;
        default:
          break;
      }
      continue;
    }

    if (item_type != 0)
      continue;

    if (item_tag == HID_MAIN_ITEM_INPUT) {
      const uint8_t report_id = global.report_id;
      if ((value & 0x01) == 0 && global.report_size > 0 && global.report_count > 0) {
        if (global.usage_page == HID_USAGE_PAGE_KEYBOARD) {
          bool already_added = false;
          for (uint8_t index = 0; index < this->key_report_id_count_; index++)
            already_added = already_added || this->key_report_ids_[index] == report_id;
          if (!already_added && this->key_report_id_count_ < this->key_report_ids_.size())
            this->key_report_ids_[this->key_report_id_count_++] = report_id;
        } else if (global.usage_page == HID_USAGE_PAGE_CONSUMER &&
                   this->consumer_input_fields_.size() < MAX_CONSUMER_INPUT_FIELDS && global.report_size <= 32 &&
                   global.report_count <= UINT16_MAX &&
                   static_cast<uint64_t>(global.report_size) * global.report_count <= UINT16_MAX &&
                   static_cast<size_t>(report_bit_offsets[report_id]) +
                           static_cast<size_t>(global.report_size) * global.report_count <=
                       usb_host::USB_MAX_PACKET_SIZE * 8) {
          ConsumerInputField field{};
          field.report_id = report_id;
          field.bit_offset = report_bit_offsets[report_id];
          field.report_size = static_cast<uint16_t>(global.report_size);
          field.report_count = static_cast<uint16_t>(global.report_count);
          field.variable = value & 0x02;
          field.usage_min = local_usage_min;
          field.usage_max = local_usage_max;
          field.usage_count = local_usage_count;
          std::copy_n(local_usages.begin(), local_usage_count, field.usages.begin());
          this->consumer_input_fields_.push_back(field);
        }
      }
      const uint64_t input_bits = static_cast<uint64_t>(global.report_size) * global.report_count;
      if (input_bits <= UINT16_MAX && report_bit_offsets[report_id] <= UINT16_MAX - input_bits)
        report_bit_offsets[report_id] += static_cast<uint16_t>(input_bits);
    }

    // Local usages apply to one main item only, including collections.
    local_usage_count = 0;
    local_usage_min = 0;
    local_usage_max = 0;
  }

  if (this->key_report_id_count_ == 0 && this->consumer_input_fields_.empty())
    ESP_LOGW(TAG, "Report descriptor has no keyboard or consumer-control input fields");
  ESP_LOGD(TAG, "HID keyboard descriptor parsed: report IDs=%u, keyboard IDs=%u, consumer fields=%zu",
           this->has_report_ids_, this->key_report_id_count_, this->consumer_input_fields_.size());
}

bool USBHIDKeyboardComponent::is_keyboard_report_(uint8_t report_id) const {
  for (uint8_t index = 0; index < this->key_report_id_count_; index++) {
    if (this->key_report_ids_[index] == report_id)
      return true;
  }
  return false;
}

bool USBHIDKeyboardComponent::is_consumer_report_(uint8_t report_id) const {
  for (const auto &field : this->consumer_input_fields_) {
    if (field.report_id == report_id)
      return true;
  }
  return false;
}

void USBHIDKeyboardComponent::process_input_report(const uint8_t *data, size_t length) {
  if (data == nullptr)
    return;

  size_t report_offset = 0;
  uint8_t report_id = 0;
  if (this->has_report_ids_) {
    if (length == 0)
      return;
    report_id = data[0];
    report_offset = 1;
  }
  const bool keyboard_report = this->is_keyboard_report_(report_id);
  const bool consumer_report = this->is_consumer_report_(report_id);
  if (!keyboard_report && !consumer_report)
    return;
  const uint8_t *report = data + report_offset;
  const size_t report_length = length - report_offset;

  if (keyboard_report)
    this->process_keyboard_report_(report, report_length);
  if (consumer_report)
    this->process_consumer_report_(report_id, report, report_length);
}

void USBHIDKeyboardComponent::process_keyboard_report_(const uint8_t *report, size_t length) {
  if (length < BOOT_KEYBOARD_REPORT_SIZE)
    return;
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
      this->key_state_callbacks_.call((HID_USAGE_PAGE_KEYBOARD << HID_USAGE_PAGE_SHIFT) | key, true);
    } else if (!current_keys[key] && this->previous_keys_[key]) {
      this->key_state_callbacks_.call((HID_USAGE_PAGE_KEYBOARD << HID_USAGE_PAGE_SHIFT) | key, false);
    }
  }
  this->previous_keys_ = current_keys;
}

void USBHIDKeyboardComponent::process_consumer_report_(uint8_t report_id, const uint8_t *report, size_t length) {
  std::array<uint16_t, MAX_MEDIA_KEYS_PER_REPORT> current_usages{};
  size_t current_count = 0;
  const size_t available_bits = length * 8;

  for (const auto &field : this->consumer_input_fields_) {
    if (field.report_id != report_id)
      continue;
    const size_t field_bits = static_cast<size_t>(field.report_size) * field.report_count;
    if (field.report_size == 0 || field.report_size > 32 || field.bit_offset + field_bits > available_bits)
      return;  // Incomplete report: keep the previous state until all fields are present.

    for (uint16_t element = 0; element < field.report_count; element++) {
      const size_t start_bit = field.bit_offset + static_cast<size_t>(element) * field.report_size;
      uint32_t value = 0;
      for (uint16_t bit = 0; bit < field.report_size; bit++) {
        if (report[(start_bit + bit) / 8] & (1 << ((start_bit + bit) % 8)))
          value |= static_cast<uint32_t>(1) << bit;
      }

      uint16_t usage = 0;
      if (field.variable) {
        if (value == 0)
          continue;
        if (element < field.usage_count) {
          usage = field.usages[element];
        } else if (field.usage_max >= field.usage_min) {
          const uint32_t ranged_usage = static_cast<uint32_t>(field.usage_min) + element;
          if (ranged_usage <= field.usage_max)
            usage = static_cast<uint16_t>(ranged_usage);
        }
      } else {
        usage = static_cast<uint16_t>(value & 0xFFFF);
      }
      if (usage == 0)
        continue;
      bool already_added = false;
      for (size_t index = 0; index < current_count; index++)
        already_added = already_added || current_usages[index] == usage;
      if (!already_added && current_count < current_usages.size())
        current_usages[current_count++] = usage;
    }
  }

  for (size_t previous_index = 0; previous_index < this->previous_consumer_key_count_; previous_index++) {
    const auto &previous = this->previous_consumer_keys_[previous_index];
    if (previous.report_id != report_id)
      continue;
    bool still_pressed = false;
    for (size_t index = 0; index < current_count; index++)
      still_pressed = still_pressed || current_usages[index] == previous.usage;
    if (!still_pressed) {
      this->key_state_callbacks_.call((HID_USAGE_PAGE_CONSUMER << HID_USAGE_PAGE_SHIFT) | previous.usage, false);
    }
  }

  std::array<ActiveConsumerKey, MAX_MEDIA_KEYS_PER_REPORT> next_keys{};
  size_t next_count = 0;
  for (size_t index = 0; index < this->previous_consumer_key_count_; index++) {
    if (this->previous_consumer_keys_[index].report_id != report_id && next_count < next_keys.size())
      next_keys[next_count++] = this->previous_consumer_keys_[index];
  }
  for (size_t current_index = 0; current_index < current_count; current_index++) {
    const uint16_t usage = current_usages[current_index];
    bool was_pressed = false;
    for (size_t index = 0; index < this->previous_consumer_key_count_; index++) {
      const auto &previous = this->previous_consumer_keys_[index];
      was_pressed = was_pressed || (previous.report_id == report_id && previous.usage == usage);
    }
    if (!was_pressed) {
      this->key_state_callbacks_.call((HID_USAGE_PAGE_CONSUMER << HID_USAGE_PAGE_SHIFT) | usage, true);
    }
    if (next_count < next_keys.size())
      next_keys[next_count++] = {usage, report_id};
  }
  this->previous_consumer_keys_ = next_keys;
  this->previous_consumer_key_count_ = next_count;
}

}  // namespace esphome::usb_hid_keyboard
