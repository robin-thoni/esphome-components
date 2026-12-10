#pragma once

#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/components/nfc/nfc_tag.h"
#include "esphome/components/pn532/pn532.h"

#include <string>
#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace esphome::tesla_key_card {

class TeslaKeyCardKnownTrigger : public Trigger<std::string, std::string, std::string, const nfc::NfcTag &> {};
class TeslaKeyCardNewTrigger : public Trigger<std::string, std::string, const nfc::NfcTag &> {};

class TeslaKeyCardComponent : public Component {
 public:
  void set_pn532(pn532::PN532 *pn532) { this->pn532_ = pn532; }
  void add_known_card(const std::string &public_key, const std::string &name) {
    this->known_cards_.emplace_back(public_key, name);
  }
  void register_known_trigger(TeslaKeyCardKnownTrigger *trigger) { this->known_triggers_.push_back(trigger); }
  void register_new_trigger(TeslaKeyCardNewTrigger *trigger) { this->new_triggers_.push_back(trigger); }
  void on_tag(const std::string &uid, const nfc::NfcTag &tag);

 protected:
  bool read_public_key_(std::array<uint8_t, 65> &public_key);
  bool authenticate_(const std::array<uint8_t, 65> &card_public_key, const std::string &uid);
  bool transceive_apdu_logged_(const char *description, std::span<const uint8_t> apdu,
                               std::vector<uint8_t> &response, uint32_t timeout_ms = 500);

  pn532::PN532 *pn532_{nullptr};
  std::vector<std::pair<std::string, std::string>> known_cards_;
  std::vector<TeslaKeyCardKnownTrigger *> known_triggers_;
  std::vector<TeslaKeyCardNewTrigger *> new_triggers_;
};

}  // namespace esphome::tesla_key_card
