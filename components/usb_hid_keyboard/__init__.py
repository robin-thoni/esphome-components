from esphome import automation
import esphome.codegen as cg
from esphome.components.usb_hid import USBHIDComponent
import esphome.config_validation as cv
from esphome.const import CONF_ID
from esphome.types import ConfigType

AUTO_LOAD = ["usb_hid"]
CODEOWNERS = ["@robin-thoni"]
DEPENDENCIES = ["usb_hid"]
DOMAIN = "usb_hid_keyboard"

CONF_USB_HID_ID = "usb_hid_id"
CONF_ON_KEY_PRESS = "on_key_press"
CONF_ON_KEY_RELEASE = "on_key_release"
CONF_ON_MEDIA_KEY_PRESS = "on_media_key_press"
CONF_ON_MEDIA_KEY_RELEASE = "on_media_key_release"

usb_hid_keyboard_ns = cg.esphome_ns.namespace("usb_hid_keyboard")
USBHIDKeyboardComponent = usb_hid_keyboard_ns.class_(
    "USBHIDKeyboardComponent", cg.Component
)

CONFIG_SCHEMA = cv.ensure_list(
    cv.COMPONENT_SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(USBHIDKeyboardComponent),
            cv.Required(CONF_USB_HID_ID): cv.use_id(USBHIDComponent),
            cv.Optional(CONF_ON_KEY_PRESS): automation.validate_automation({}),
            cv.Optional(CONF_ON_KEY_RELEASE): automation.validate_automation({}),
            cv.Optional(CONF_ON_MEDIA_KEY_PRESS): automation.validate_automation({}),
            cv.Optional(CONF_ON_MEDIA_KEY_RELEASE): automation.validate_automation({}),
        }
    )
)


async def to_code(config: list[ConfigType]) -> None:
    for device in config:
        var = cg.new_Pvariable(device[CONF_ID])
        await cg.register_component(var, device)
        parent = await cg.get_variable(device[CONF_USB_HID_ID])
        cg.add(var.set_parent(parent))
        for automation_config in device.get(CONF_ON_KEY_PRESS, []):
            await automation.build_callback_automation(
                var, "add_on_key_press_callback", [(cg.uint8, "key")], automation_config
            )
        for automation_config in device.get(CONF_ON_KEY_RELEASE, []):
            await automation.build_callback_automation(
                var, "add_on_key_release_callback", [(cg.uint8, "key")], automation_config
            )
        for automation_config in device.get(CONF_ON_MEDIA_KEY_PRESS, []):
            await automation.build_callback_automation(
                var, "add_on_media_key_press_callback", [(cg.uint16, "key")], automation_config
            )
        for automation_config in device.get(CONF_ON_MEDIA_KEY_RELEASE, []):
            await automation.build_callback_automation(
                var, "add_on_media_key_release_callback", [(cg.uint16, "key")], automation_config
            )
