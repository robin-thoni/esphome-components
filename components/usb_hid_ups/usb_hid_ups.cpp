#include "usb_hid_ups.h"
#include "esphome/core/log.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace esphome::usb_hid_ups {

static constexpr uint16_t HID_USAGE_PAGE_BATTERY_SYSTEM = 0x85;
static constexpr uint16_t HID_USAGE_REMAINING_CAPACITY = 0x66;
static constexpr uint16_t HID_USAGE_PAGE_POWER_DEVICE = 0x84;
static constexpr uint16_t HID_USAGE_INPUT = 0x1A;
static constexpr uint16_t HID_USAGE_OUTPUT = 0x1C;
static constexpr uint16_t HID_USAGE_VOLTAGE = 0x30;
static constexpr uint16_t HID_USAGE_FREQUENCY = 0x32;
static constexpr uint32_t HID_UNIT_VOLT = 0x00F0D121;
static constexpr uint32_t HID_UNIT_HERTZ = 0x0000F001;
static constexpr uint8_t HID_MAIN_ITEM_INPUT = 8;
static constexpr uint8_t HID_MAIN_ITEM_FEATURE = 11;

struct UnitDefinition {
  uint32_t code;
  int8_t base_exponent;
};

// HID PDC specifies the unit-code exponent baseline to subtract from UnitExponent
// to obtain the value's physical unit (volts, hertz, etc.).
static constexpr UnitDefinition PDC_UNITS[] = {
    {HID_UNIT_VOLT, 7},
    {HID_UNIT_HERTZ, 0},
};

static int8_t get_unit_base_exponent(uint32_t unit_code) {
  for (const auto &unit : PDC_UNITS)
    if (unit.code == unit_code)
      return unit.base_exponent;
  return 0;
}

struct MetricDefinition {
  USBHIDUPSSensorMetric metric;
  const char *name;
  uint16_t usage_page;
  uint16_t usage;
  uint16_t collection_usage_page;
  uint16_t collection_usage;
  float maximum;
};

static constexpr MetricDefinition METRICS[] = {
    {USBHIDUPSSensorMetric::BATTERY_PERCENTAGE, "Battery percentage", HID_USAGE_PAGE_BATTERY_SYSTEM,
     HID_USAGE_REMAINING_CAPACITY, 0, 0, 100.0f},
    {USBHIDUPSSensorMetric::INPUT_VOLTAGE, "Input voltage", HID_USAGE_PAGE_POWER_DEVICE, HID_USAGE_VOLTAGE,
     HID_USAGE_PAGE_POWER_DEVICE, HID_USAGE_INPUT, 0.0f},
    {USBHIDUPSSensorMetric::INPUT_FREQUENCY, "Input frequency", HID_USAGE_PAGE_POWER_DEVICE, HID_USAGE_FREQUENCY,
     HID_USAGE_PAGE_POWER_DEVICE, HID_USAGE_INPUT, 0.0f},
    {USBHIDUPSSensorMetric::OUTPUT_VOLTAGE, "Output voltage", HID_USAGE_PAGE_POWER_DEVICE, HID_USAGE_VOLTAGE,
     HID_USAGE_PAGE_POWER_DEVICE, HID_USAGE_OUTPUT, 0.0f},
    {USBHIDUPSSensorMetric::OUTPUT_FREQUENCY, "Output frequency", HID_USAGE_PAGE_POWER_DEVICE, HID_USAGE_FREQUENCY,
     HID_USAGE_PAGE_POWER_DEVICE, HID_USAGE_OUTPUT, 0.0f},
};

ESPHOME_LOG_TAG(TAG, "usb_hid_ups");

void USBHIDUPSComponent::setup() {
  this->parent_->add_report_descriptor_callback([this](const uint8_t *data, size_t length) {
    this->process_report_descriptor(data, length);
  });
  this->parent_->add_input_report_callback([this](const uint8_t *data, size_t length) {
    this->process_input_report(data, length);
  });
  this->parent_->add_on_connection_callback([this](bool) {
    this->feature_report_in_flight_ = false;
    this->next_feature_report_id_ = 0;
  });
}

void USBHIDUPSComponent::update() {
  if (!this->parent_->is_connected() || this->feature_report_in_flight_)
    return;
  this->next_feature_report_id_ = 0;
  this->poll_feature_reports_();
}

void USBHIDUPSComponent::dump_config() {
  for (const auto &definition : METRICS) {
    const auto count = [&definition](const std::vector<Field> &fields) {
      return std::count_if(fields.begin(), fields.end(), [&definition](const Field &field) {
        return field.metric == definition.metric;
      });
    };
    ESP_LOGCONFIG(TAG, "USB HID UPS %s fields: %d input, %d feature", definition.name,
                  static_cast<int>(count(this->input_fields_)), static_cast<int>(count(this->feature_fields_)));
  }
}

void USBHIDUPSComponent::process_report_descriptor(const uint8_t *data, size_t length) {
  struct GlobalState {
    uint32_t usage_page{0};
    uint32_t report_size{0};
    uint32_t report_count{0};
    uint32_t unit{0};
    uint8_t report_id{0};
    int8_t exponent{0};
  };

  this->input_fields_.clear();
  this->feature_fields_.clear();
  this->feature_report_lengths_.fill(0);
  this->has_report_ids_ = false;
  std::array<uint32_t, 256> input_report_bit_offsets{};
  std::array<uint32_t, 256> feature_report_bit_offsets{};
  std::array<GlobalState, 8> global_stack{};
  uint8_t global_stack_size = 0;
  std::array<uint32_t, 16> local_usages{};
  uint8_t local_usage_count = 0;
  uint32_t local_usage_min = 0;
  uint32_t local_usage_max = 0;
  std::array<uint32_t, 16> collection_usages{};
  uint8_t collection_depth = 0;
  GlobalState global{};
  size_t offset = 0;

  while (offset < length) {
    const uint8_t prefix = data[offset++];
    if (prefix == 0xFE) {
      if (offset + 2 > length) break;
      const size_t item_length = data[offset];
      offset += 2;
      if (offset + item_length > length) break;
      offset += item_length;
      continue;
    }
    const uint8_t size_code = prefix & 0x03;
    const size_t item_size = size_code == 3 ? 4 : size_code;
    const uint8_t item_type = (prefix >> 2) & 0x03;
    const uint8_t item_tag = (prefix >> 4) & 0x0F;
    if (offset + item_size > length) break;
    uint32_t value = 0;
    for (size_t byte = 0; byte < item_size; byte++)
      value |= static_cast<uint32_t>(data[offset + byte]) << (8 * byte);
    offset += item_size;

    if (item_type == 1) {
      switch (item_tag) {
        case 0: global.usage_page = value & 0xFFFF; break;
        case 7: global.report_size = value; break;
        case 8:
          global.report_id = value & 0xFF;
          this->has_report_ids_ = true;
          break;
        case 9: global.report_count = value; break;
        case 6: global.unit = value; break;
        case 5: {
          int8_t exponent = value & 0x0F;
          if (exponent & 0x08) exponent -= 0x10;
          global.exponent = exponent;
          break;
        }
        case 10:
          if (global_stack_size < global_stack.size()) global_stack[global_stack_size++] = global;
          break;
        case 11:
          if (global_stack_size > 0) global = global_stack[--global_stack_size];
          break;
        default: break;
      }
      continue;
    }
    if (item_type == 2) {
      if (item_tag == 0 && local_usage_count < local_usages.size()) local_usages[local_usage_count++] = value;
      else if (item_tag == 1) local_usage_min = value;
      else if (item_tag == 2) local_usage_max = value;
      continue;
    }
    if (item_type != 0) continue;

    if (item_tag == 10) {  // Collection
      if (collection_depth < collection_usages.size()) {
        uint32_t collection_usage = local_usage_count > 0 ? local_usages[0] : local_usage_min;
        if ((collection_usage >> 16) == 0)
          collection_usage |= global.usage_page << 16;
        collection_usages[collection_depth++] = collection_usage;
      }
    } else if (item_tag == 12) {  // End Collection
      if (collection_depth > 0)
        collection_depth--;
    } else if ((item_tag == HID_MAIN_ITEM_INPUT || item_tag == HID_MAIN_ITEM_FEATURE) && global.report_size > 0 &&
               global.report_count > 0) {
      const bool is_feature = item_tag == HID_MAIN_ITEM_FEATURE;
      auto &report_bit_offsets = is_feature ? feature_report_bit_offsets : input_report_bit_offsets;
      const uint64_t item_bits = static_cast<uint64_t>(global.report_size) * global.report_count;
      // Some MGE/Eaton report descriptors mark live measurements as Constant (bit 0 set).
      // Keep the targeted UPS usages below when they are Variable, even with that nonconforming flag.
      if ((value & 0x02) != 0 && global.report_size <= 32 && item_bits <= UINT16_MAX &&
          report_bit_offsets[global.report_id] + item_bits <= UINT16_MAX) {
        for (uint32_t element = 0; element < global.report_count; element++) {
          uint32_t full_usage = 0;
          if (element < local_usage_count) full_usage = local_usages[element];
          else if (local_usage_max >= local_usage_min &&
                   (local_usage_min & 0xFFFF) + element <= (local_usage_max & 0xFFFF))
            full_usage = (local_usage_min & 0xFFFF0000) | ((local_usage_min + element) & 0xFFFF);
          const uint16_t usage = full_usage & 0xFFFF;
          const uint16_t usage_page = full_usage >> 16 ? full_usage >> 16 : global.usage_page;
          for (const auto &definition : METRICS) {
            if (usage_page != definition.usage_page || usage != definition.usage)
              continue;
            bool collection_matches = definition.collection_usage == 0;
            for (uint8_t depth = 0; !collection_matches && depth < collection_depth; depth++) {
              const uint32_t collection_usage = collection_usages[depth];
              if ((collection_usage >> 16) == definition.collection_usage_page &&
                  (collection_usage & 0xFFFF) == definition.collection_usage)
                collection_matches = true;
            }
            if (!collection_matches)
              continue;
            auto &fields = is_feature ? this->feature_fields_ : this->input_fields_;
            if (fields.size() >= 32)
              continue;
            const uint32_t bit_offset = report_bit_offsets[global.report_id] + element * global.report_size;
            if (bit_offset > UINT16_MAX)
              continue;
            fields.push_back({static_cast<uint16_t>(bit_offset), global.report_id,
                              static_cast<uint8_t>(global.report_size), definition.metric,
                              static_cast<int8_t>(global.exponent - get_unit_base_exponent(global.unit))});
          }
        }
      }
      if (item_bits <= UINT16_MAX && report_bit_offsets[global.report_id] <= UINT16_MAX - item_bits)
        report_bit_offsets[global.report_id] += item_bits;
    }
    local_usage_count = 0;
    local_usage_min = 0;
    local_usage_max = 0;
  }

  for (uint16_t report_id = 0; report_id < 256; report_id++) {
    const bool report_has_ups_fields = std::any_of(
        this->feature_fields_.begin(), this->feature_fields_.end(),
        [report_id](const Field &field) { return field.report_id == report_id; });
    if (!report_has_ups_fields)
      continue;
    const size_t report_size = (feature_report_bit_offsets[report_id] + 7) / 8 + (this->has_report_ids_ ? 1 : 0);
    if (report_size > usb_host::USB_MAX_PACKET_SIZE - usb_host::SETUP_PACKET_SIZE) {
      ESP_LOGW(TAG, "Feature report ID %u is too large to request (%zu bytes)", report_id, report_size);
      continue;
    }
    this->feature_report_lengths_[report_id] = report_size;
    ESP_LOGD(TAG, "Feature report ID %u contains UPS data; requesting %zu bytes", report_id, report_size);
  }

  bool missing_metric = false;
  for (const auto &definition : METRICS) {
    const auto count = [&definition](const std::vector<Field> &fields) {
      return std::count_if(fields.begin(), fields.end(), [&definition](const Field &field) {
        return field.metric == definition.metric;
      });
    };
    const auto input_count = count(this->input_fields_);
    const auto feature_count = count(this->feature_fields_);
    ESP_LOGD(TAG, "Found %d %s input and %d feature field(s)", static_cast<int>(input_count), definition.name,
             static_cast<int>(feature_count));
    if (input_count == 0 && feature_count == 0) {
      ESP_LOGW(TAG, "HID descriptor has no %s field", definition.name);
      missing_metric = true;
    }
  }

  if (missing_metric) {
    ESP_LOGW(TAG, "Dumping %zu-byte HID report descriptor for diagnosis", length);
    for (size_t start = 0; start < length; start += 32) {
      char hex[32 * 3 + 1]{};
      size_t hex_length = 0;
      const size_t end = std::min(start + 32, length);
      for (size_t index = start; index < end; index++)
        hex_length += std::snprintf(hex + hex_length, sizeof(hex) - hex_length, "%02X ",
                                    static_cast<unsigned>(data[index]));
      ESP_LOGD(TAG, "HID RD %04zu: %s", start, hex);
    }
  }
}

void USBHIDUPSComponent::process_input_report(const uint8_t *data, size_t length) {
  if (data == nullptr) return;
  size_t data_offset = 0;
  uint8_t report_id = 0;
  if (this->has_report_ids_) {
    if (length == 0) return;
    report_id = data[data_offset++];
  }
  this->publish_report_fields_(this->input_fields_, report_id, data, length, data_offset);
}

void USBHIDUPSComponent::process_feature_report(uint8_t report_id, const uint8_t *data, size_t length) {
  if (data == nullptr)
    return;
  size_t data_offset = 0;
  // Some devices include the Report ID in the GET_REPORT payload, while others
  // return only the data fields because the ID was already specified in wValue.
  const size_t expected_length = this->feature_report_lengths_[report_id];
  if (this->has_report_ids_ && length >= expected_length && length > 0 && data[0] == report_id)
    data_offset = 1;
  if (length < expected_length && data_offset == 0)
    ESP_LOGD(TAG, "Feature report ID %u returned %zu bytes; expected %zu", report_id, length, expected_length);
  this->publish_report_fields_(this->feature_fields_, report_id, data, length, data_offset);
}

void USBHIDUPSComponent::publish_report_fields_(const std::vector<Field> &fields, uint8_t report_id,
                                               const uint8_t *data, size_t length, size_t data_offset) {
  for (const auto &field : fields) {
    if (field.report_id != report_id) continue;
    const size_t field_bytes = (field.bit_offset + field.report_size + 7) / 8;
    if (data_offset + field_bytes > length)
      continue;
    uint32_t value = 0;
    for (uint8_t bit = 0; bit < field.report_size; bit++) {
      const size_t report_bit = field.bit_offset + bit;
      if (data[data_offset + report_bit / 8] & (1U << (report_bit % 8)))
        value |= static_cast<uint32_t>(1) << bit;
    }
    float scaled_value = static_cast<float>(value * std::pow(10.0, field.exponent));
    for (const auto &definition : METRICS) {
      if (definition.metric != field.metric)
        continue;
      if (definition.maximum > 0.0f)
        scaled_value = std::min(scaled_value, definition.maximum);
      break;
    }
    this->sensor_callbacks_.call(field.metric, scaled_value);
  }
}

void USBHIDUPSComponent::poll_feature_reports_() {
  if (!this->parent_->is_connected() || this->feature_report_in_flight_)
    return;
  for (uint16_t report_id = this->next_feature_report_id_; report_id < this->feature_report_lengths_.size();
       report_id++) {
    const uint16_t report_length = this->feature_report_lengths_[report_id];
    if (report_length == 0)
      continue;
    this->next_feature_report_id_ = report_id + 1;
    this->feature_report_in_flight_ = true;
    if (this->parent_->get_report(
            3, static_cast<uint8_t>(report_id), report_length,
            [this, report_id](bool success, const uint8_t *data, size_t length) {
              this->feature_report_in_flight_ = false;
              if (success)
                this->process_feature_report(static_cast<uint8_t>(report_id), data, length);
              else
                ESP_LOGW(TAG, "Could not read feature report ID %u", report_id);
              this->poll_feature_reports_();
            }))
      return;
    ESP_LOGW(TAG, "Could not queue feature report ID %u", report_id);
    this->feature_report_in_flight_ = false;
  }
  this->next_feature_report_id_ = 0;
}

}  // namespace esphome::usb_hid_ups
