from esphome import automation
import esphome.codegen as cg
from esphome.components.usb_hid import USBHIDComponent
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_TRIGGER_ID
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
USBHIDKeyTrigger = usb_hid_keyboard_ns.class_(
    "USBHIDKeyTrigger", automation.Trigger.template(cg.uint8)
)
USBHIDMediaKeyTrigger = usb_hid_keyboard_ns.class_(
    "USBHIDMediaKeyTrigger", automation.Trigger.template(cg.uint16)
)

CONFIG_SCHEMA = cv.ensure_list(
    cv.COMPONENT_SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(USBHIDKeyboardComponent),
            cv.Required(CONF_USB_HID_ID): cv.use_id(USBHIDComponent),
            cv.Optional(CONF_ON_KEY_PRESS): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(USBHIDKeyTrigger)}
            ),
            cv.Optional(CONF_ON_KEY_RELEASE): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(USBHIDKeyTrigger)}
            ),
            cv.Optional(CONF_ON_MEDIA_KEY_PRESS): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(USBHIDMediaKeyTrigger)}
            ),
            cv.Optional(CONF_ON_MEDIA_KEY_RELEASE): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(USBHIDMediaKeyTrigger)}
            ),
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
            trigger = cg.new_Pvariable(automation_config[CONF_TRIGGER_ID])
            cg.add(var.register_key_press_trigger(trigger))
            await automation.build_automation(trigger, [(cg.uint8, "key")], automation_config)
        for automation_config in device.get(CONF_ON_KEY_RELEASE, []):
            trigger = cg.new_Pvariable(automation_config[CONF_TRIGGER_ID])
            cg.add(var.register_key_release_trigger(trigger))
            await automation.build_automation(trigger, [(cg.uint8, "key")], automation_config)
        for automation_config in device.get(CONF_ON_MEDIA_KEY_PRESS, []):
            trigger = cg.new_Pvariable(automation_config[CONF_TRIGGER_ID])
            cg.add(var.register_media_key_press_trigger(trigger))
            await automation.build_automation(trigger, [(cg.uint16, "key")], automation_config)
        for automation_config in device.get(CONF_ON_MEDIA_KEY_RELEASE, []):
            trigger = cg.new_Pvariable(automation_config[CONF_TRIGGER_ID])
            cg.add(var.register_media_key_release_trigger(trigger))
            await automation.build_automation(trigger, [(cg.uint16, "key")], automation_config)
