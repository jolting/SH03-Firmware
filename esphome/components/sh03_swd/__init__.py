"""sh03_swd - back up and reprogram the SH03 dryer's GD32F303 over SWD.

Bit-banged SWD on two GPIOs. Provides:
  * GET /sh03/dump.bin - streams the GD32's 256 KiB flash (your backup)
  * POST /sh03/flash - writes a full firmware image (armed, after two backups)
  * probe() / arm() / reset_target() for buttons
  * a text sensor with the link state and flash progress
"""
# Copyright (C) 2026  Hunter Laux
#
# This file may be distributed under the terms of the GNU GPLv3 license.


from esphome import pins
import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import CONF_ID

DEPENDENCIES = ["network"]
AUTO_LOAD = ["web_server_base", "text_sensor", "sha256"]

CONF_SWCLK_PIN = "swclk_pin"
CONF_SWDIO_PIN = "swdio_pin"
CONF_CLOCK_DELAY_US = "clock_delay_us"
CONF_FIRMWARE_STATUS = "firmware_status"

sh03_swd_ns = cg.esphome_ns.namespace("sh03_swd")
Sh03Swd = sh03_swd_ns.class_("Sh03Swd", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(Sh03Swd),
        cv.Required(CONF_SWCLK_PIN): pins.internal_gpio_output_pin_schema,
        cv.Required(CONF_SWDIO_PIN): pins.internal_gpio_output_pin_schema,
        cv.Optional(CONF_CLOCK_DELAY_US, default=2): cv.int_range(min=0, max=100),
        cv.Optional(CONF_FIRMWARE_STATUS): text_sensor.text_sensor_schema(
            icon="mdi:chip", entity_category="diagnostic"
        ),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_swclk_pin(await cg.gpio_pin_expression(config[CONF_SWCLK_PIN])))
    cg.add(var.set_swdio_pin(await cg.gpio_pin_expression(config[CONF_SWDIO_PIN])))
    cg.add(var.set_clock_delay_us(config[CONF_CLOCK_DELAY_US]))
    if CONF_FIRMWARE_STATUS in config:
        sens = await text_sensor.new_text_sensor(config[CONF_FIRMWARE_STATUS])
        cg.add(var.set_status_sensor(sens))
