import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components.usb_hid import USBHIDComponent
from esphome.const import CONF_ID
from esphome.types import ConfigType

DEPENDENCIES = ["usb_hid"]
AUTO_LOAD = ["usb_hid"]
CODEOWNERS = ["@robin-thoni"]

CONF_USB_HID_ID = "usb_hid_id"
usb_hid_ups_ns = cg.esphome_ns.namespace("usb_hid_ups")
USBHIDUPSComponent = usb_hid_ups_ns.class_(
    "USBHIDUPSComponent", cg.PollingComponent, cg.Parented.template(USBHIDComponent)
)

CONFIG_SCHEMA = cv.ensure_list(
    cv.COMPONENT_SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(USBHIDUPSComponent),
            cv.Required(CONF_USB_HID_ID): cv.use_id(USBHIDComponent),
        }
    ).extend(cv.polling_component_schema("5s"))
)


async def to_code(config: list[ConfigType]) -> None:
    for device in config:
        var = cg.new_Pvariable(device[CONF_ID])
        await cg.register_component(var, device)
        parent = await cg.get_variable(device[CONF_USB_HID_ID])
        await cg.register_parented(var, parent)
