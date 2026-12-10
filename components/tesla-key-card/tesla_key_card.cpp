#include "tesla_key_card.h"
#include "esphome/core/log.h"

#include <algorithm>
#include <array>
#include <cstdint>

#include <psa/crypto.h>

namespace esphome::tesla_key_card {

static constexpr char TAG[] = "tesla_key_card";

namespace {

constexpr std::array<uint8_t, 10> TPK_AID = {0xF4, 0x65, 0x73, 0x6C, 0x61, 0x4C, 0x6F, 0x67, 0x69, 0x63};
constexpr std::array<uint8_t, 10> TKC_AID = {0x74, 0x65, 0x73, 0x6C, 0x61, 0x4C, 0x6F, 0x67, 0x69, 0x63};
constexpr std::array<uint8_t, 5> SELECT_HEADER = {0x00, 0xA4, 0x04, 0x00, 0x0A};
constexpr std::array<uint8_t, 5> GET_PUBLIC_KEY = {0x80, 0x04, 0x00, 0x00, 0x00};

bool sw_is_success(const std::vector<uint8_t> &response) {
  return response.size() >= 2 && response[response.size() - 2] == 0x90 && response.back() == 0x00;
}

std::string bytes_to_hex(const uint8_t *bytes, size_t length) {
  static constexpr char HEX_DIGITS[] = "0123456789ABCDEF";
  std::string result;
  result.reserve(length * 2);
  for (size_t i = 0; i < length; i++) {
    const uint8_t byte = bytes[i];
    result.push_back(HEX_DIGITS[byte >> 4]);
    result.push_back(HEX_DIGITS[byte & 0x0F]);
  }
  return result;
}

template<typename Container> void log_hex(const char *description, const Container &bytes) {
  ESP_LOGVV(TAG, "%s (%u bytes): %s", description, bytes.size(), bytes_to_hex(bytes.data(), bytes.size()).c_str());
}

void secure_clear(uint8_t *data, size_t length) {
  volatile uint8_t *p = data;
  while (length-- > 0)
    *p++ = 0;
}

struct PsaKey {
  psa_key_id_t id{PSA_KEY_ID_NULL};
  ~PsaKey() {
    if (this->id != PSA_KEY_ID_NULL)
      psa_destroy_key(this->id);
  }
};

}  // namespace

bool TeslaKeyCardComponent::transceive_apdu_logged_(const char *description, std::span<const uint8_t> apdu,
                                                     std::vector<uint8_t> &response, uint32_t timeout_ms) {
  ESP_LOGVV(TAG, "%s APDU TX (%u bytes): %s", description, apdu.size(), bytes_to_hex(apdu.data(), apdu.size()).c_str());
  if (!this->pn532_->transceive_apdu(apdu, response, timeout_ms)) {
    ESP_LOGVV(TAG, "%s APDU failed inside PN532 InDataExchange; see PN532 log for cause", description);
    return false;
  }
  ESP_LOGVV(TAG, "%s APDU RX (%u bytes): %s", description, response.size(),
            bytes_to_hex(response.data(), response.size()).c_str());
  return true;
}

bool TeslaKeyCardComponent::read_public_key_(std::array<uint8_t, 65> &public_key) {
  std::vector<uint8_t> apdu(SELECT_HEADER.begin(), SELECT_HEADER.end());
  std::vector<uint8_t> response;
  apdu.insert(apdu.end(), TPK_AID.begin(), TPK_AID.end());
  bool selected = this->transceive_apdu_logged_("SELECT TPK AID", apdu, response);
  if (!selected) {
    ESP_LOGD(TAG, "SELECT TPK AID transport failed; trying Tesla Key Card AID");
  } else if (!sw_is_success(response)) {
    if (response.size() >= 2)
      ESP_LOGD(TAG, "SELECT TPK AID returned SW=%02X%02X; trying Tesla Key Card AID",
               response[response.size() - 2], response.back());
    else
      ESP_LOGD(TAG, "SELECT TPK AID returned a truncated response; trying Tesla Key Card AID");
  }
  if (!selected || !sw_is_success(response)) {
    apdu.assign(SELECT_HEADER.begin(), SELECT_HEADER.end());
    apdu.insert(apdu.end(), TKC_AID.begin(), TKC_AID.end());
    selected = this->transceive_apdu_logged_("SELECT Tesla Key Card AID", apdu, response);
    if (!selected) {
      ESP_LOGW(TAG, "SELECT Tesla Key Card AID failed at PN532 transport");
      return false;
    }
    if (!sw_is_success(response)) {
      if (response.size() >= 2)
        ESP_LOGW(TAG, "SELECT Tesla Key Card AID rejected with SW=%02X%02X", response[response.size() - 2],
                 response.back());
      else
        ESP_LOGW(TAG, "SELECT Tesla Key Card AID returned a truncated response (%u bytes)", response.size());
      return false;
    }
  }

  if (!this->transceive_apdu_logged_("GET PUBLIC KEY (INS 04)", GET_PUBLIC_KEY, response)) {
    ESP_LOGW(TAG, "GET PUBLIC KEY (INS 04) failed at PN532 transport");
    return false;
  }
  if (!sw_is_success(response)) {
    if (response.size() >= 2)
      ESP_LOGW(TAG, "GET PUBLIC KEY (INS 04) rejected with SW=%02X%02X", response[response.size() - 2], response.back());
    else
      ESP_LOGW(TAG, "GET PUBLIC KEY (INS 04) returned a truncated response (%u bytes)", response.size());
    return false;
  }

  // INS 04 returns 04 || X(32) || Y(32) || SW1 || SW2 for an uncompressed P-256 point.
  if (response.size() != 67 || response[0] != 0x04) {
    ESP_LOGW(TAG, "GET PUBLIC KEY (INS 04) returned an invalid point (data length %u, format byte 0x%02X)",
             response.size() >= 2 ? response.size() - 2 : 0, response.empty() ? 0xFF : response[0]);
    return false;
  }
  std::copy_n(response.begin(), public_key.size(), public_key.begin());
  log_hex("Card public key", public_key);
  return true;
}

bool TeslaKeyCardComponent::authenticate_(const std::array<uint8_t, 65> &card_public_key, const std::string &uid) {
  std::array<uint8_t, 16> challenge{};
  std::array<uint8_t, 65> reader_public_key{};
  std::array<uint8_t, 32> shared_secret{};
  std::array<uint8_t, 20> shared_secret_sha1{};
  std::array<uint8_t, 16> plaintext{};
  std::array<uint8_t, 16> sha1_plaintext{};
  psa_key_attributes_t ec_attributes = PSA_KEY_ATTRIBUTES_INIT;
  PsaKey ec_key;
  bool authenticated = false;
  const char *failure_reason = "unknown";
  psa_status_t psa_status = PSA_SUCCESS;
  size_t output_length = 0;

  if (!esphome::random_bytes(challenge.data(), challenge.size())) {
    failure_reason = "secure random generation";
    goto cleanup;
  }
  log_hex("Authentication challenge", challenge);
  psa_status = psa_crypto_init();
  if (psa_status != PSA_SUCCESS) {
    failure_reason = "PSA crypto initialization";
    goto cleanup;
  }

  psa_set_key_type(&ec_attributes, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
  psa_set_key_bits(&ec_attributes, 256);
  psa_set_key_usage_flags(&ec_attributes, PSA_KEY_USAGE_DERIVE);
  psa_set_key_algorithm(&ec_attributes, PSA_ALG_ECDH);
  psa_status = psa_generate_key(&ec_attributes, &ec_key.id);
  if (psa_status != PSA_SUCCESS) {
    psa_reset_key_attributes(&ec_attributes);
    failure_reason = "reader ephemeral P-256 key generation";
    goto cleanup;
  }
  psa_reset_key_attributes(&ec_attributes);

  psa_status = psa_export_public_key(ec_key.id, reader_public_key.data(), reader_public_key.size(), &output_length);
  if (psa_status != PSA_SUCCESS ||
      output_length != reader_public_key.size() || reader_public_key[0] != 0x04)
  {
    failure_reason = "reader public key export";
    goto cleanup;
  }
  log_hex("Reader ephemeral public key", reader_public_key);
  log_hex("Card public key used for ECDH", card_public_key);

  psa_status = psa_raw_key_agreement(PSA_ALG_ECDH, ec_key.id, card_public_key.data(), card_public_key.size(),
                                     shared_secret.data(), shared_secret.size(), &output_length);
  if (psa_status != PSA_SUCCESS ||
      output_length != shared_secret.size())
  {
    failure_reason = "ECDH with card public key";
    goto cleanup;
  }
  log_hex("ECDH shared secret", shared_secret);

  {
    std::vector<uint8_t> authenticate_apdu{0x80, 0x11, 0x00, 0x00, 0x51};
    authenticate_apdu.insert(authenticate_apdu.end(), reader_public_key.begin(), reader_public_key.end());
    authenticate_apdu.insert(authenticate_apdu.end(), challenge.begin(), challenge.end());
    authenticate_apdu.push_back(0x00);  // Le
    std::vector<uint8_t> response;
    if (!this->transceive_apdu_logged_("AUTHENTICATE (INS 11)", authenticate_apdu, response, 2000)) {
      failure_reason = "PN532 INS 11 exchange";
      goto cleanup;
    }
    if (response.size() < 2 || !sw_is_success(response)) {
      failure_reason = "card INS 11 response/status";
      if (response.size() >= 2)
        ESP_LOGW(TAG, "INS 11 returned SW=%02X%02X (response length %u)", response[response.size() - 2],
                 response.back(), response.size());
      else
        ESP_LOGW(TAG, "INS 11 returned a truncated response (%u bytes)", response.size());
      goto cleanup;
    }
    if (response.size() != 18) {
      failure_reason = "card INS 11 response length";
      ESP_LOGW(TAG, "INS 11 response has %u bytes; expected 18 (16 response bytes plus SW)", response.size());
      goto cleanup;
    }

    log_hex("Expected challenge plaintext (first 4 bytes may be replaced by card)", challenge);
    log_hex("Actual encrypted card response", response);

    auto decrypt_with_aes_key = [&](const uint8_t *key_bytes, std::array<uint8_t, 16> &output,
                                    size_t &decrypted_length) -> psa_status_t {
      psa_key_attributes_t aes_attributes = PSA_KEY_ATTRIBUTES_INIT;
      PsaKey aes_key;
      psa_set_key_type(&aes_attributes, PSA_KEY_TYPE_AES);
      psa_set_key_bits(&aes_attributes, 128);
      psa_set_key_usage_flags(&aes_attributes, PSA_KEY_USAGE_DECRYPT);
      psa_set_key_algorithm(&aes_attributes, PSA_ALG_ECB_NO_PADDING);
      psa_status_t status = psa_import_key(&aes_attributes, key_bytes, 16, &aes_key.id);
      psa_reset_key_attributes(&aes_attributes);
      if (status != PSA_SUCCESS)
        return status;
      return psa_cipher_decrypt(aes_key.id, PSA_ALG_ECB_NO_PADDING, response.data(), 16, output.data(),
                                output.size(), &decrypted_length);
    };

    auto matches_challenge = [&](const std::array<uint8_t, 16> &candidate) {
      uint8_t difference = 0;
      for (size_t i = 4; i < challenge.size(); i++)
        difference |= challenge[i] ^ candidate[i];
      return difference == 0;
    };

    size_t raw_decrypted_length = 0;
    psa_status_t raw_status = decrypt_with_aes_key(shared_secret.data(), plaintext, raw_decrypted_length);
    const bool raw_key_match = raw_status == PSA_SUCCESS && raw_decrypted_length == plaintext.size() &&
                               matches_challenge(plaintext);
    ESP_LOGVV(TAG, "Raw ECDH AES key (first 16 bytes): %s", bytes_to_hex(shared_secret.data(), 16).c_str());
    if (raw_status == PSA_SUCCESS && raw_decrypted_length == plaintext.size())
      log_hex("Plaintext using raw ECDH AES key", plaintext);
    else
      ESP_LOGVV(TAG, "Raw ECDH AES decrypt failed (PSA status %d, output length %u)", static_cast<int>(raw_status),
                raw_decrypted_length);
    ESP_LOGVV(TAG, "Raw ECDH key challenge comparison: %s", raw_key_match ? "MATCH" : "MISMATCH");

    size_t sha1_length = 0;
    psa_status_t sha1_status = psa_hash_compute(PSA_ALG_SHA_1, shared_secret.data(), shared_secret.size(),
                                                shared_secret_sha1.data(), shared_secret_sha1.size(), &sha1_length);
    size_t sha1_decrypted_length = 0;
    psa_status_t sha1_decrypt_status = PSA_ERROR_NOT_SUPPORTED;
    bool sha1_key_match = false;
    if (sha1_status == PSA_SUCCESS && sha1_length == shared_secret_sha1.size()) {
      sha1_decrypt_status = decrypt_with_aes_key(shared_secret_sha1.data(), sha1_plaintext, sha1_decrypted_length);
      sha1_key_match = sha1_decrypt_status == PSA_SUCCESS && sha1_decrypted_length == sha1_plaintext.size() &&
                       matches_challenge(sha1_plaintext);
      ESP_LOGVV(TAG, "SHA-1(ECDH) AES key (first 16 digest bytes): %s",
                bytes_to_hex(shared_secret_sha1.data(), 16).c_str());
      if (sha1_decrypt_status == PSA_SUCCESS && sha1_decrypted_length == sha1_plaintext.size())
        log_hex("Plaintext using SHA-1(ECDH) AES key", sha1_plaintext);
      else
        ESP_LOGVV(TAG, "SHA-1(ECDH) AES decrypt failed (PSA status %d, output length %u)",
                  static_cast<int>(sha1_decrypt_status), sha1_decrypted_length);
    } else {
      ESP_LOGVV(TAG, "SHA-1(ECDH) unavailable (PSA status %d, output length %u)", static_cast<int>(sha1_status),
                sha1_length);
    }

    authenticated = raw_key_match || sha1_key_match;
    if (raw_key_match) {
      ESP_LOGVV(TAG, "Challenge verified with raw ECDH key derivation");
    } else if (sha1_key_match) {
      plaintext = sha1_plaintext;
      ESP_LOGVV(TAG, "Challenge verified with SHA-1(ECDH) key derivation");
    }

    // The card may randomize challenge bytes 0..3. The protocol authenticates bytes 4..15.
    ESP_LOGVV(TAG, "Challenge bytes 4..15 comparison: %s", authenticated ? "MATCH" : "MISMATCH");
    if (!authenticated) {
      if (sha1_status != PSA_SUCCESS || sha1_length != shared_secret_sha1.size()) {
        psa_status = sha1_status;
        failure_reason = "SHA-1(ECDH) derivation";
      } else if (sha1_decrypt_status != PSA_SUCCESS) {
        psa_status = sha1_decrypt_status;
        failure_reason = "SHA-1(ECDH) AES decrypt";
      } else {
        failure_reason = "challenge plaintext mismatch";
      }
    }
  }

cleanup:
  if (!authenticated) {
    if (psa_status != PSA_SUCCESS)
      ESP_LOGW(TAG, "Authentication for UID %s failed at %s (PSA status %d)", uid.c_str(), failure_reason,
               static_cast<int>(psa_status));
    else
      ESP_LOGW(TAG, "Authentication for UID %s failed at %s", uid.c_str(), failure_reason);
  }
  secure_clear(shared_secret.data(), shared_secret.size());
  secure_clear(shared_secret_sha1.data(), shared_secret_sha1.size());
  secure_clear(plaintext.data(), plaintext.size());
  secure_clear(sha1_plaintext.data(), sha1_plaintext.size());
  secure_clear(challenge.data(), challenge.size());
  secure_clear(reader_public_key.data(), reader_public_key.size());
  return authenticated;
}

void TeslaKeyCardComponent::on_tag(const std::string &uid, const nfc::NfcTag &tag) {
  if (this->pn532_ == nullptr)
    return;

  std::array<uint8_t, 65> key_bytes{};
  if (!this->read_public_key_(key_bytes)) {
    ESP_LOGW("tesla_key_card", "Could not select Gauss/Tesla application or read P-256 public key from UID %s", uid.c_str());
    return;
  }

  if (!this->authenticate_(key_bytes, uid)) {
    return;
  }

  const std::string public_key = bytes_to_hex(key_bytes.data(), key_bytes.size());

  const auto known_card = std::find_if(this->known_cards_.begin(), this->known_cards_.end(),
                                       [&public_key](const auto &card) { return card.first == public_key; });
  if (known_card != this->known_cards_.end()) {
    for (auto *trigger : this->known_triggers_)
      trigger->trigger(uid, public_key, known_card->second, tag);
  } else {
    for (auto *trigger : this->new_triggers_)
      trigger->trigger(uid, public_key, tag);
  }
}

}  // namespace esphome::tesla_key_card
