#include "rtc_pcf85063.h"

#include <stdint.h>

#define PCF85063_ADDR     0x51
#define PCF85063_REG_SEC  0x04
#define PCF85063_OS_BIT   0x80

static i2c_master_dev_handle_t s_dev;

static uint8_t bcd2bin(uint8_t v) { return (v & 0x0F) + (v >> 4) * 10; }
static uint8_t bin2bcd(uint8_t v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

/* Broj dana od 1970-01-01 za zadani datum (gregorijanski kalendar). */
static int64_t days_from_civil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

esp_err_t pcf_rtc_init(i2c_master_bus_handle_t bus)
{
    if (s_dev) {
        return ESP_OK;
    }
    if (!bus) {
        return ESP_ERR_INVALID_ARG;
    }
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = PCF85063_ADDR,
        .scl_speed_hz = 400000,
    };
    return i2c_master_bus_add_device(bus, &cfg, &s_dev);
}

esp_err_t pcf_rtc_read(time_t *out_utc)
{
    if (!s_dev || !out_utc) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t reg = PCF85063_REG_SEC;
    uint8_t b[7];
    esp_err_t err = i2c_master_transmit_receive(s_dev, &reg, 1, b, sizeof(b), 100);
    if (err != ESP_OK) {
        return err;
    }
    if (b[0] & PCF85063_OS_BIT) {
        return ESP_ERR_INVALID_STATE;
    }
    const int sec = bcd2bin(b[0] & 0x7F);
    const int min = bcd2bin(b[1] & 0x7F);
    const int hour = bcd2bin(b[2] & 0x3F);
    const int day = bcd2bin(b[3] & 0x3F);
    const int month = bcd2bin(b[5] & 0x1F);
    const int year = 2000 + bcd2bin(b[6]);

    if (year < 2025 || month < 1 || month > 12 || day < 1 || day > 31) {
        return ESP_ERR_INVALID_STATE;
    }
    const int64_t days = days_from_civil(year, (unsigned)month, (unsigned)day);
    *out_utc = (time_t)(days * 86400 + hour * 3600 + min * 60 + sec);
    return ESP_OK;
}

esp_err_t pcf_rtc_write(time_t utc)
{
    if (!s_dev) {
        return ESP_ERR_INVALID_STATE;
    }
    struct tm t;
    gmtime_r(&utc, &t);
    const uint8_t buf[8] = {
        PCF85063_REG_SEC,
        bin2bcd((uint8_t)t.tm_sec),          /* upisom se brise OS zastavica */
        bin2bcd((uint8_t)t.tm_min),
        bin2bcd((uint8_t)t.tm_hour),
        bin2bcd((uint8_t)t.tm_mday),
        (uint8_t)t.tm_wday,
        bin2bcd((uint8_t)(t.tm_mon + 1)),
        bin2bcd((uint8_t)(t.tm_year % 100)),
    };
    return i2c_master_transmit(s_dev, buf, sizeof(buf), 100);
}
