import esphome.codegen as cg
from esphome.components.esp32 import (
    VARIANT_ESP32H4,
    VARIANT_ESP32P4,
    VARIANT_ESP32S2,
    VARIANT_ESP32S3,
    VARIANT_ESP32S31,
    only_on_variant,
)
from esphome.components.usb_host import register_usb_client, usb_device_schema
import esphome.config_validation as cv
from esphome.const import CONF_DEVICES, CONF_ID
import esphome.final_validate as fv
from esphome.cpp_types import Component
from esphome.types import ConfigType

AUTO_LOAD = ["usb_host"]
DEPENDENCIES = ["esp32"]
CODEOWNERS = ["@robin-thoni"]
DOMAIN = "usb_hid"

usb_hid_ns = cg.esphome_ns.namespace("usb_hid")
USBHIDComponent = usb_hid_ns.class_("USBHIDComponent", Component)
CONF_INTERFACE = "interface"

DEVICE_SCHEMA = usb_device_schema(USBHIDComponent).extend(
    {cv.Optional(CONF_INTERFACE, default=0): cv.int_range(min=0, max=255)}
)
CONFIG_SCHEMA = cv.All(
    cv.ensure_list(DEVICE_SCHEMA),
    only_on_variant(
        supported=[
            VARIANT_ESP32H4,
            VARIANT_ESP32P4,
            VARIANT_ESP32S2,
            VARIANT_ESP32S3,
            VARIANT_ESP32S31,
        ]
    ),
)


async def to_code(config: list[ConfigType]) -> None:
    for device in config:
        var = await register_usb_client(device)
        cg.add(var.set_interface_number(device[CONF_INTERFACE]))


def _clients_overlap(first: ConfigType, second: ConfigType) -> bool:
    for key, wildcard in (
        ("vid", 0),
        ("pid", 0),
        ("manufacturer", None),
        ("product", None),
    ):
        first_value = first.get(key)
        second_value = second.get(key)
        if wildcard not in (first_value, second_value) and first_value != second_value:
            return False
    return True


def _final_validate(config: list[ConfigType]) -> list[ConfigType]:
    full_config = fv.full_config.get()
    usb_host_devices = (full_config.get("usb_host") or {}).get(CONF_DEVICES) or []
    usb_uart_devices = full_config.get("usb_uart") or []
    for hid in config:
        for other in [*usb_host_devices, *usb_uart_devices]:
            if _clients_overlap(hid, other):
                raise cv.Invalid(
                    f"usb_hid '{hid[CONF_ID]}' may overlap another USB client '{other[CONF_ID]}'; "
                    "ensure that it does not claim the same interface"
                )
    # ESP-IDF allows separate clients to claim different interfaces on a composite device.
    for index, hid in enumerate(config):
        for other in config[index + 1 :]:
            if _clients_overlap(hid, other) and hid[CONF_INTERFACE] == other[CONF_INTERFACE]:
                raise cv.Invalid(
                    f"usb_hid devices '{hid[CONF_ID]}' and '{other[CONF_ID]}' may claim the same interface"
                )
    return config


FINAL_VALIDATE_SCHEMA = _final_validate
