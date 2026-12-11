import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.components.usb_hid_ups import USBHIDUPSComponent, usb_hid_ups_ns
from esphome.const import CONF_TYPE, ICON_BATTERY, STATE_CLASS_MEASUREMENT, UNIT_HERTZ, UNIT_PERCENT, UNIT_VOLT

DEPENDENCIES = ["usb_hid_ups"]

CONF_USB_HID_UPS_ID = "usb_hid_ups_id"

USBHIDUPSSensor = usb_hid_ups_ns.class_(
    "USBHIDUPSSensor",
    sensor.Sensor,
    cg.Component,
    cg.Parented.template(USBHIDUPSComponent),
)

SENSOR_TYPES = {
    "battery_percentage": {
        "metric_id": 1,
        "usage_page": 0x85,
        "usage": 0x66,
        "collection_usage_page": 0,
        "collection_usage": 0,
        "maximum": 100.0,
        "unit": UNIT_PERCENT,
        "icon": ICON_BATTERY,
        "accuracy_decimals": 0,
    },
    "input_voltage": {
        "metric_id": 2,
        "usage_page": 0x84,
        "usage": 0x30,
        "collection_usage_page": 0x84,
        "collection_usage": 0x1A,
        "maximum": 0.0,
        "unit": UNIT_VOLT,
        "icon": "mdi:flash",
        "accuracy_decimals": 1,
    },
    "input_frequency": {
        "metric_id": 3,
        "usage_page": 0x84,
        "usage": 0x32,
        "collection_usage_page": 0x84,
        "collection_usage": 0x1A,
        "maximum": 0.0,
        "unit": UNIT_HERTZ,
        "icon": "mdi:sine-wave",
        "accuracy_decimals": 1,
    },
    "output_voltage": {
        "metric_id": 4,
        "usage_page": 0x84,
        "usage": 0x30,
        "collection_usage_page": 0x84,
        "collection_usage": 0x1C,
        "maximum": 0.0,
        "unit": UNIT_VOLT,
        "icon": "mdi:flash",
        "accuracy_decimals": 1,
    },
    "output_frequency": {
        "metric_id": 5,
        "usage_page": 0x84,
        "usage": 0x32,
        "collection_usage_page": 0x84,
        "collection_usage": 0x1C,
        "maximum": 0.0,
        "unit": UNIT_HERTZ,
        "icon": "mdi:sine-wave",
        "accuracy_decimals": 1,
    },
}

CONFIG_SCHEMA = cv.typed_schema(
    {
        sensor_type: sensor.sensor_schema(
            USBHIDUPSSensor,
            unit_of_measurement=options["unit"],
            icon=options["icon"],
            accuracy_decimals=options["accuracy_decimals"],
            state_class=STATE_CLASS_MEASUREMENT,
        ).extend(
            {
                cv.GenerateID(): cv.declare_id(USBHIDUPSSensor),
                cv.Required(CONF_USB_HID_UPS_ID): cv.use_id(USBHIDUPSComponent),
            }
        )
        for sensor_type, options in SENSOR_TYPES.items()
    }
)


async def to_code(config):
    var = await sensor.new_sensor(config)
    await cg.register_component(var, config)
    parent = await cg.get_variable(config[CONF_USB_HID_UPS_ID])
    await cg.register_parented(var, parent)
    options = SENSOR_TYPES[config[CONF_TYPE]]
    cg.add(var.set_metric_id(options["metric_id"]))
    cg.add(var.set_usage_page(options["usage_page"]))
    cg.add(var.set_usage(options["usage"]))
    cg.add(var.set_collection_usage_page(options["collection_usage_page"]))
    cg.add(var.set_collection_usage(options["collection_usage"]))
    cg.add(var.set_maximum(options["maximum"]))
