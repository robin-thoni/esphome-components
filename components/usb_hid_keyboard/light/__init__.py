import esphome.codegen as cg
from esphome.components import light
import esphome.config_validation as cv
from esphome.types import ConfigType

from .. import USBHIDKeyboardComponent, usb_hid_keyboard_ns

DEPENDENCIES = ["usb_hid_keyboard"]

CONF_USB_HID_KEYBOARD_ID = "usb_hid_keyboard_id"
CONF_INDICATOR = "indicator"

INDICATOR_USAGES = {
    "num_lock": 0x01,
    "caps_lock": 0x02,
    "scroll_lock": 0x03,
    "compose": 0x04,
    "kana": 0x05,
}

USBHIDKeyboardIndicatorLightOutput = usb_hid_keyboard_ns.class_(
    "USBHIDKeyboardIndicatorLightOutput",
    light.LightOutput,
    cg.Component,
    cg.Parented.template(USBHIDKeyboardComponent),
)

CONFIG_SCHEMA = (
    light.light_schema(USBHIDKeyboardIndicatorLightOutput, light.LightType.BINARY)
    .extend(
        {
            cv.GenerateID(CONF_USB_HID_KEYBOARD_ID): cv.use_id(USBHIDKeyboardComponent),
            cv.Required(CONF_INDICATOR): cv.one_of(*INDICATOR_USAGES, lower=True),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config: ConfigType) -> None:
    parent = await cg.get_variable(config[CONF_USB_HID_KEYBOARD_ID])
    var = await light.new_light(config, parent)
    await cg.register_component(var, config)
    cg.add(var.set_indicator_usage(INDICATOR_USAGES[config[CONF_INDICATOR]]))
