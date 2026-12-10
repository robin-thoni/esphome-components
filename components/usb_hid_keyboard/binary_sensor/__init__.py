import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor
from esphome.components.usb_hid_keyboard import (
    USBHIDKeyboardComponent,
    usb_hid_keyboard_ns,
)

DEPENDENCIES = ["usb_hid_keyboard"]

CONF_USB_HID_KEYBOARD_ID = "usb_hid_keyboard_id"
CONF_KEY = "key"

USBHIDKeyBinarySensor = usb_hid_keyboard_ns.class_(
    "USBHIDKeyBinarySensor",
    binary_sensor.BinarySensor,
    cg.Component,
    cg.Parented.template(USBHIDKeyboardComponent),
)

CONFIG_SCHEMA = (
    binary_sensor.binary_sensor_schema(USBHIDKeyBinarySensor)
    .extend(
        {
            cv.Required(CONF_USB_HID_KEYBOARD_ID): cv.use_id(USBHIDKeyboardComponent),
            # A HID key ID is encoded as (usage page << 16) | usage.
            cv.Required(CONF_KEY): cv.int_range(min=0, max=0xFFFFFFFF),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await binary_sensor.new_binary_sensor(config)
    await cg.register_component(var, config)
    await cg.register_parented(var, config[CONF_USB_HID_KEYBOARD_ID])
    cg.add(var.set_key_id(config[CONF_KEY]))
