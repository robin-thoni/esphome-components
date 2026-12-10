#pragma once

#include "../usb_hid_keyboard.h"
#include "esphome/components/light/light_output.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"

namespace esphome::usb_hid_keyboard {

class USBHIDKeyboardIndicatorLightOutput final : public light::LightOutput,
                                                 public Component,
                                                 public Parented<USBHIDKeyboardComponent> {
 public:
  explicit USBHIDKeyboardIndicatorLightOutput(USBHIDKeyboardComponent *parent) : Parented(parent) {}

  void set_indicator_usage(uint8_t usage) { this->indicator_usage_ = usage; }

  light::LightTraits get_traits() override {
    auto traits = light::LightTraits();
    traits.set_supported_color_modes({light::ColorMode::ON_OFF});
    return traits;
  }

  void write_state(light::LightState *state) override {
    bool on;
    state->current_values_as_binary(&on);
    this->parent_->set_indicator_state(this->indicator_usage_, on);
  }

 protected:
  uint8_t indicator_usage_{0};
};

}  // namespace esphome::usb_hid_keyboard
