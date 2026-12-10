import re

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import esp32, nfc, pn532
from esphome.const import CONF_ID, CONF_TRIGGER_ID
from esphome.core import CORE

DEPENDENCIES = ["pn532"]
AUTO_LOAD = ["nfc"]

tesla_key_card_ns = cg.esphome_ns.namespace("tesla_key_card")
TeslaKeyCardComponent = tesla_key_card_ns.class_("TeslaKeyCardComponent", cg.Component)
TeslaKeyCardKnownTrigger = tesla_key_card_ns.class_(
    "TeslaKeyCardKnownTrigger",
    automation.Trigger.template(cg.std_string, cg.std_string, cg.std_string, nfc.NfcTagConstRef),
)
TeslaKeyCardNewTrigger = tesla_key_card_ns.class_(
    "TeslaKeyCardNewTrigger",
    automation.Trigger.template(cg.std_string, cg.std_string, nfc.NfcTagConstRef),
)

CONF_PN532_ID = "pn532_id"
CONF_KNOWN_CARDS = "known_cards"
CONF_NAME = "name"
CONF_PUBLIC_KEY = "public_key"
CONF_ON_KNOWN_CARD = "on_known_card"
CONF_ON_NEW_CARD = "on_new_card"


def validate_public_key(value):
    value = cv.string(value).upper()
    digits = re.sub(r"[^0-9A-F]", "", value)
    if re.sub(r"[0-9A-F]", "", value):
        raise cv.Invalid("Public key may contain only hexadecimal digits and separators")
    if len(digits) == 128:
        digits = "04" + digits
    if len(digits) != 130 or not digits.startswith("04"):
        raise cv.Invalid("Public key must be an uncompressed P-256 point (65 bytes, starting with 04)")
    return digits


KNOWN_CARD_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_NAME): cv.string,
        cv.Required(CONF_PUBLIC_KEY): validate_public_key,
    }
)


_AUTOMATION_SCHEMA = automation.validate_automation(
    {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(TeslaKeyCardKnownTrigger)}
)
_NEW_AUTOMATION_SCHEMA = automation.validate_automation(
    {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(TeslaKeyCardNewTrigger)}
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(TeslaKeyCardComponent),
        cv.GenerateID(CONF_PN532_ID): cv.use_id(pn532.PN532),
        cv.Optional(CONF_KNOWN_CARDS, default=[]): cv.ensure_list(KNOWN_CARD_SCHEMA),
        cv.Optional(CONF_ON_KNOWN_CARD): _AUTOMATION_SCHEMA,
        cv.Optional(CONF_ON_NEW_CARD): _NEW_AUTOMATION_SCHEMA,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    if not CORE.is_esp32:
        raise cv.Invalid("tesla_key_card authentication currently requires ESP32 PSA crypto support")
    esp32.require_mbedtls_ecp()

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    pn532_var = await cg.get_variable(config[CONF_PN532_ID])
    cg.add(var.set_pn532(pn532_var))
    cg.add(
        pn532_var.add_on_tag_callback(
            cg.RawExpression(
                f"[component = {var}](const std::string &uid, const esphome::nfc::NfcTag &tag) "
                "{ component->on_tag(uid, tag); }"
            )
        )
    )
    for card in config[CONF_KNOWN_CARDS]:
        cg.add(var.add_known_card(card[CONF_PUBLIC_KEY], card[CONF_NAME]))
    if CONF_ON_KNOWN_CARD in config:
        for conf in config[CONF_ON_KNOWN_CARD]:
            trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID])
            cg.add(var.register_known_trigger(trigger))
            await automation.build_automation(
                trigger,
                [(cg.std_string, "uid"), (cg.std_string, "public_key"), (cg.std_string, "name"), (nfc.NfcTagConstRef, "tag")],
                conf,
            )
    if CONF_ON_NEW_CARD in config:
        for conf in config[CONF_ON_NEW_CARD]:
            trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID])
            cg.add(var.register_new_trigger(trigger))
            await automation.build_automation(
                trigger,
                [(cg.std_string, "uid"), (cg.std_string, "public_key"), (nfc.NfcTagConstRef, "tag")],
                conf,
            )
