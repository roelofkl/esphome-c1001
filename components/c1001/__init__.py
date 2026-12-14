"""ESPHome external component for the DFRobot C1001 (SEN0623) 60 GHz mmWave sensor.

Written by Claude for Roelof, Dec 2026. Protocol taken from DFRobot's MIT-licensed
DFRobot_HumanDetection library. Frames: 53 59 <ctrl> <cmd> <lenH> <lenL> <data..> <sum> 54 43.
The sensor reports changes by itself (cmd without bit 7) and answers queries (cmd | 0x80);
both are handled the same way.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import uart, sensor, binary_sensor, text_sensor, select, button
from esphome.const import (
    CONF_ID, DEVICE_CLASS_OCCUPANCY, DEVICE_CLASS_MOTION, DEVICE_CLASS_DISTANCE,
    STATE_CLASS_MEASUREMENT, UNIT_CENTIMETER, UNIT_PERCENT, ENTITY_CATEGORY_CONFIG,
    ENTITY_CATEGORY_DIAGNOSTIC, DEVICE_CLASS_RESTART, DEVICE_CLASS_SAFETY,
)

CODEOWNERS = ["@roelofkl"]
DEPENDENCIES = ["uart"]
AUTO_LOAD = ["sensor", "binary_sensor", "text_sensor", "select", "button"]

c1001_ns = cg.esphome_ns.namespace("c1001")
C1001 = c1001_ns.class_("C1001Component", cg.PollingComponent, uart.UARTDevice)
C1001ModeSelect = c1001_ns.class_("C1001ModeSelect", select.Select)
C1001RestartButton = c1001_ns.class_("C1001RestartButton", button.Button)

MODES = ["Sleep", "Fall"]

SENSORS = {
    "body_movement": sensor.sensor_schema(unit_of_measurement=UNIT_PERCENT, icon="mdi:run", accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
    "distance": sensor.sensor_schema(unit_of_measurement=UNIT_CENTIMETER, device_class=DEVICE_CLASS_DISTANCE, accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
    "heart_rate": sensor.sensor_schema(unit_of_measurement="bpm", icon="mdi:heart-pulse", accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
    "breathing_rate": sensor.sensor_schema(unit_of_measurement="br/min", icon="mdi:lungs", accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
    "sleep_quality_score": sensor.sensor_schema(icon="mdi:sleep", accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
    # End-of-night summary (sleep statistics report, 84 0F / 84 8F)
    "sleep_duration": sensor.sensor_schema(unit_of_measurement="min", icon="mdi:sleep", accuracy_decimals=0),
    "light_sleep_percent": sensor.sensor_schema(unit_of_measurement=UNIT_PERCENT, icon="mdi:sleep", accuracy_decimals=0),
    "deep_sleep_percent": sensor.sensor_schema(unit_of_measurement=UNIT_PERCENT, icon="mdi:sleep", accuracy_decimals=0),
    "wake_duration": sensor.sensor_schema(unit_of_measurement="min", icon="mdi:eye", accuracy_decimals=0),
    "out_of_bed_duration": sensor.sensor_schema(unit_of_measurement="min", icon="mdi:bed-empty", accuracy_decimals=0),
    "out_of_bed_count": sensor.sensor_schema(icon="mdi:bed-empty", accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
    "turnovers": sensor.sensor_schema(icon="mdi:rotate-3d-variant", accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
    "night_average_heart_rate": sensor.sensor_schema(unit_of_measurement="bpm", icon="mdi:heart-pulse", accuracy_decimals=0),
    "night_average_breathing_rate": sensor.sensor_schema(unit_of_measurement="br/min", icon="mdi:lungs", accuracy_decimals=0),
    "apnea_events": sensor.sensor_schema(icon="mdi:lungs", accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT),
}
BINARY = {
    "presence": binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_OCCUPANCY),
    "motion": binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_MOTION),
    "in_bed": binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_OCCUPANCY, icon="mdi:bed"),
    "fall": binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_SAFETY),
    "static_residency": binary_sensor.binary_sensor_schema(icon="mdi:human-handsdown"),
}
TEXT = {
    "movement_state": text_sensor.text_sensor_schema(icon="mdi:human"),
    "breathing_state": text_sensor.text_sensor_schema(icon="mdi:lungs"),
    "sleep_state": text_sensor.text_sensor_schema(icon="mdi:sleep"),
    "work_mode_reported": text_sensor.text_sensor_schema(entity_category=ENTITY_CATEGORY_DIAGNOSTIC, icon="mdi:cog"),
}

CONFIG_SCHEMA = (
    cv.Schema({
        cv.GenerateID(): cv.declare_id(C1001),
        cv.Optional("work_mode"): select.select_schema(C1001ModeSelect, entity_category=ENTITY_CATEGORY_CONFIG, icon="mdi:radar"),
        cv.Optional("restart"): button.button_schema(C1001RestartButton, device_class=DEVICE_CLASS_RESTART, entity_category=ENTITY_CATEGORY_CONFIG),
        **{cv.Optional(k): v for k, v in SENSORS.items()},
        **{cv.Optional(k): v for k, v in BINARY.items()},
        **{cv.Optional(k): v for k, v in TEXT.items()},
    })
    .extend(cv.polling_component_schema("5s"))
    .extend(uart.UART_DEVICE_SCHEMA)
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema("c1001", baud_rate=115200, require_tx=True, require_rx=True)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)
    for key in SENSORS:
        if key in config:
            cg.add(getattr(var, f"set_{key}_sensor")(await sensor.new_sensor(config[key])))
    for key in BINARY:
        if key in config:
            cg.add(getattr(var, f"set_{key}_binary_sensor")(await binary_sensor.new_binary_sensor(config[key])))
    for key in TEXT:
        if key in config:
            cg.add(getattr(var, f"set_{key}_text_sensor")(await text_sensor.new_text_sensor(config[key])))
    if "work_mode" in config:
        s = await select.new_select(config["work_mode"], options=MODES)
        await cg.register_parented(s, config[CONF_ID])
        cg.add(var.set_work_mode_select(s))
    if "restart" in config:
        b = await button.new_button(config["restart"])
        await cg.register_parented(b, config[CONF_ID])
