import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.components.usb_hid_ups import USBHIDUPSComponent, usb_hid_ups_ns
from esphome.const import (
    CONF_TYPE,
    DEVICE_CLASS_APPARENT_POWER,
    DEVICE_CLASS_DURATION,
    DEVICE_CLASS_POWER,
    ICON_BATTERY,
    STATE_CLASS_MEASUREMENT,
    UNIT_HERTZ,
    UNIT_PERCENT,
    UNIT_SECOND,
    UNIT_VOLT,
    UNIT_VOLT_AMPS,
    UNIT_WATT,
)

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
    "output_apparent_power": {
        "metric_id": 6,
        "usage_page": 0x84,
        "usage": 0x33,
        "collection_usage_page": 0x84,
        "collection_usage": 0x1C,
        "maximum": 0.0,
        "unit": UNIT_VOLT_AMPS,
        "icon": "mdi:flash",
        "accuracy_decimals": 0,
        "device_class": DEVICE_CLASS_APPARENT_POWER,
    },
    "nominal_apparent_power": {
        "metric_id": 7,
        "usage_page": 0x84,
        "usage": 0x43,
        "collection_usage_page": 0x84,
        "collection_usage": 0x1E,
        "maximum": 0.0,
        "unit": UNIT_VOLT_AMPS,
        "icon": "mdi:flash",
        "accuracy_decimals": 0,
        "device_class": DEVICE_CLASS_APPARENT_POWER,
    },
    "output_real_power": {
        "metric_id": 8,
        "usage_page": 0x84,
        "usage": 0x34,
        "collection_usage_page": 0x84,
        "collection_usage": 0x1C,
        "maximum": 0.0,
        "unit": UNIT_WATT,
        "icon": "mdi:flash",
        "accuracy_decimals": 0,
        "device_class": DEVICE_CLASS_POWER,
    },
    "battery_runtime": {
        "metric_id": 9,
        "usage_page": 0x85,
        "usage": 0x68,
        "collection_usage_page": 0,
        "collection_usage": 0,
        "maximum": 0.0,
        "unit": UNIT_SECOND,
        "icon": "mdi:timer-outline",
        "accuracy_decimals": 0,
        "device_class": DEVICE_CLASS_DURATION,
    },
}

def _sensor_schema(options):
    schema_options = {
        "unit_of_measurement": options["unit"],
        "icon": options["icon"],
        "accuracy_decimals": options["accuracy_decimals"],
        "state_class": STATE_CLASS_MEASUREMENT,
    }
    if "device_class" in options:
        schema_options["device_class"] = options["device_class"]
    return sensor.sensor_schema(USBHIDUPSSensor, **schema_options)


CONFIG_SCHEMA = cv.typed_schema(
    {
        sensor_type: _sensor_schema(options).extend(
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
