#pragma once

#include <time.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

/* PCF85063 sat stvarnog vremena na I2C adresi 0x51. Vrijeme se cuva u UTC-u. */
esp_err_t pcf_rtc_init(i2c_master_bus_handle_t bus);

/* Vraca ESP_ERR_INVALID_STATE ako je oscilator stajao ili vrijeme nije postavljeno. */
esp_err_t pcf_rtc_read(time_t *out_utc);

esp_err_t pcf_rtc_write(time_t utc);
