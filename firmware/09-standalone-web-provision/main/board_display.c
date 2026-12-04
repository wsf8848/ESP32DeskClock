// 引脚和ST7789T命令取自用户提供的微雪2.8寸示例，不复用7寸RGB驱动。
#include "board_display.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include <sys/time.h>
#include <time.h>
static esp_lcd_panel_io_handle_t io;
static SemaphoreHandle_t done;
static i2c_master_bus_handle_t i2c;
static i2c_master_dev_handle_t rtc;
static SemaphoreHandle_t rtc_lock;
static bool rtc_saved_ok;
static bool transfer_done(esp_lcd_panel_io_handle_t h,
                          esp_lcd_panel_io_event_data_t *e, void *ctx) {
  (void)h;
  (void)e;
  (void)ctx;
  BaseType_t wake = pdFALSE;
  xSemaphoreGiveFromISR(done, &wake);
  return wake == pdTRUE;
}
static void cmd(int c, const void *d, size_t n) {
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io, c, d, n));
}
void board_display_init(void) {
  done = xSemaphoreCreateBinary();
  assert(done);
  gpio_config_t pins = {.pin_bit_mask = (1ULL << 39) | (1ULL << 5),
                        .mode = GPIO_MODE_OUTPUT};
  ESP_ERROR_CHECK(gpio_config(&pins));
  gpio_set_level(5, 0);
  gpio_set_level(39, 0);
  vTaskDelay(pdMS_TO_TICKS(20));
  gpio_set_level(39, 1);
  vTaskDelay(pdMS_TO_TICKS(120));
  spi_bus_config_t bus = {.sclk_io_num = 40,
                          .mosi_io_num = 45,
                          .miso_io_num = -1,
                          .quadwp_io_num = -1,
                          .quadhd_io_num = -1,
                          .max_transfer_sz = 320 * 24 * 2};
  ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO));
  esp_lcd_panel_io_spi_config_t cfg = {.cs_gpio_num = 42,
                                       .dc_gpio_num = 41,
                                       .spi_mode = 0,
                                       .pclk_hz = 20 * 1000 * 1000,
                                       .trans_queue_depth = 2,
                                       .lcd_cmd_bits = 8,
                                       .lcd_param_bits = 8,
                                       .on_color_trans_done = transfer_done};
  ESP_ERROR_CHECK(
      esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI3_HOST, &cfg, &io));
  cmd(0x11, NULL, 0);
  vTaskDelay(pdMS_TO_TICKS(120));
  // 原厂COLMOD=0x55、LCMCTRL=0x80；横屏MADCTL MV=1，与原厂90度镜像相同。
#ifdef CONFIG_CLOCK_LCD_ROTATE_180
  const uint8_t madctl = 0x28;
#else
  const uint8_t madctl = 0xE8;
#endif
  cmd(0x36, &madctl, 1);
  ESP_LOGI("LCD",
           "MADCTL=0x%02x RAMCTRL=00 E0 (MSB-first), RGB565 wire big endian, "
           "SPI20MHz",
           madctl);
  cmd(0x3A, (uint8_t[]){0x55}, 1);
  // RAMCTRL ENDIAN=0: MSB-first SPI wire matches software RGB565 byte swap.
  // 旧E8将LCD改成LSB-first，同时软件swap会重复转换，导致实体颜色错误。
  cmd(0xB0, (uint8_t[]){0x00, 0xE0}, 2);
  cmd(0xB2, (uint8_t[]){0x0c, 0x0c, 0x00, 0x33, 0x33}, 5);
  cmd(0xB7, (uint8_t[]){0x75}, 1);
  cmd(0xBB, (uint8_t[]){0x1A}, 1);
  cmd(0xC0, (uint8_t[]){0x80}, 1);
  cmd(0xC2, (uint8_t[]){0x01, 0xff}, 2);
  cmd(0xC3, (uint8_t[]){0x13}, 1);
  cmd(0xC4, (uint8_t[]){0x20}, 1);
  cmd(0xC6, (uint8_t[]){0x0F}, 1);
  cmd(0xD0, (uint8_t[]){0xA4, 0xA1}, 2);
  cmd(0xE0,
      (uint8_t[]){0xD0, 0x0D, 0x14, 0x0D, 0x0D, 0x09, 0x38, 0x44, 0x4E, 0x3A,
                  0x17, 0x18, 0x2F, 0x30},
      14);
  cmd(0xE1,
      (uint8_t[]){0xD0, 0x09, 0x0F, 0x08, 0x07, 0x14, 0x37, 0x44, 0x4D, 0x38,
                  0x15, 0x16, 0x2C, 0x2E},
      14);
  cmd(0x21, NULL, 0);
  cmd(0x29, NULL, 0);
  ledc_timer_config_t timer = {.speed_mode = LEDC_LOW_SPEED_MODE,
                               .duty_resolution = LEDC_TIMER_13_BIT,
                               .timer_num = LEDC_TIMER_0,
                               .freq_hz = 5000,
                               .clk_cfg = LEDC_AUTO_CLK};
  ESP_ERROR_CHECK(ledc_timer_config(&timer));
  ledc_channel_config_t channel = {.gpio_num = 5,
                                   .speed_mode = LEDC_LOW_SPEED_MODE,
                                   .channel = LEDC_CHANNEL_0,
                                   .timer_sel = LEDC_TIMER_0,
                                   .duty = 0};
  ESP_ERROR_CHECK(ledc_channel_config(&channel));
}
void board_display_write(int x1, int y1, int x2, int y2, const uint8_t *wire) {
  assert(x1 >= 0 && x2 <= 320 && y1 >= 0 && y2 <= 240 && x1 < x2 && y1 < y2);
  uint8_t col[] = {x1 >> 8, x1, (x2 - 1) >> 8, x2 - 1},
          row[] = {y1 >> 8, y1, (y2 - 1) >> 8, y2 - 1};
  cmd(0x2A, col, 4);
  cmd(0x2B, row, 4);
  ESP_ERROR_CHECK(
      esp_lcd_panel_io_tx_color(io, 0x2C, wire, (x2 - x1) * (y2 - y1) * 2));
  if (xSemaphoreTake(done, pdMS_TO_TICKS(2000)) != pdTRUE)
    ESP_ERROR_CHECK(ESP_ERR_TIMEOUT);
  // 首帧完整写入后才开背光，避免启动时未初始化显存闪白。
  static bool backlight_ready;
  if (!backlight_ready && y2 == 240) {
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0,
                                  8191 * CONFIG_CLOCK_BACKLIGHT_PERCENT / 100));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));
    backlight_ready = true;
  }
}
static unsigned bcd(uint8_t x) { return (x >> 4) * 10 + (x & 15); }
static uint8_t tobcd(unsigned x) { return (x / 10) * 16 + x % 10; }
void board_i2c_init(void) {
  // USB供电不需要强制拉高BAT保持脚，避免改变电源按键语义。
  i2c_master_bus_config_t cfg = {.i2c_port = I2C_NUM_0,
                                 .sda_io_num = 11,
                                 .scl_io_num = 10,
                                 .clk_source = I2C_CLK_SRC_DEFAULT,
                                 .glitch_ignore_cnt = 7,
                                 .flags.enable_internal_pullup = true};
  ESP_ERROR_CHECK(i2c_new_master_bus(&cfg, &i2c));
  rtc_lock = xSemaphoreCreateMutex();
  assert(rtc_lock);
  if (i2c_master_probe(i2c, 0x51, 100) == ESP_OK) {
    i2c_device_config_t dev = {.device_address = 0x51, .scl_speed_hz = 100000};
    ESP_ERROR_CHECK(i2c_master_bus_add_device(i2c, &dev, &rtc));
    ESP_LOGI("RTC", "PCF85063 detected at 0x51");
  } else
    ESP_LOGW("RTC", "No RTC response; NTP required");
}
void board_rtc_restore(void) {
  if (!rtc)
    return;
  uint8_t reg = 4, b[7];
  xSemaphoreTake(rtc_lock, portMAX_DELAY);
  esp_err_t e = i2c_master_transmit_receive(rtc, &reg, 1, b, 7, 200);
  xSemaphoreGive(rtc_lock);
  if (e != ESP_OK || (b[0] & 0x80)) {
    ESP_LOGW("RTC", "RTC invalid/oscillator stop; not using stale date");
    return;
  }
  struct tm t = {.tm_year = 100 + bcd(b[6]),
                 .tm_mon = bcd(b[5] & 31) - 1,
                 .tm_mday = bcd(b[3] & 63),
                 .tm_hour = bcd(b[2] & 63),
                 .tm_min = bcd(b[1] & 127),
                 .tm_sec = bcd(b[0] & 127),
                 .tm_isdst = -1};
  if (t.tm_year < 124 || t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1 ||
      t.tm_mday > 31 || t.tm_hour > 23 || t.tm_min > 59 || t.tm_sec > 59)
    return;
  // Gregorian civil date to UTC epoch; no process-global timezone mutation.
  int year = t.tm_year + 1900, month = t.tm_mon + 1;
  year -= month <= 2;
  int era = year / 400, yoe = year - era * 400;
  int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + t.tm_mday - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = (int64_t)era * 146097 + doe - 719468;
  time_t now =
      (time_t)(days * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec);
  struct timeval tv = {.tv_sec = now};
  settimeofday(&tv, NULL);
  ESP_LOGI("RTC", "Restored valid RTC");
}
void board_rtc_save(void) {
  if (!rtc)
    return;
  time_t now = time(NULL);
  struct tm t;
  gmtime_r(&now, &t);
  if (t.tm_year < 124 || t.tm_year > 199)
    return;
  uint8_t b[] = {4,
                 tobcd(t.tm_sec),
                 tobcd(t.tm_min),
                 tobcd(t.tm_hour),
                 tobcd(t.tm_mday),
                 tobcd(t.tm_wday),
                 tobcd(t.tm_mon + 1),
                 tobcd(t.tm_year - 100)};
  xSemaphoreTake(rtc_lock, portMAX_DELAY);
  // 持续运行RTC，保留负载电容位；不复位日期、不掩盖无电池的断电失时。
  uint8_t control_reg = 0, control = 0;
  esp_err_t e =
      i2c_master_transmit_receive(rtc, &control_reg, 1, &control, 1, 200);
  if (e == ESP_OK) {
    uint8_t run[] = {0, (uint8_t)(control & ~0x20)};
    e = i2c_master_transmit(rtc, run, 2, 200);
  }
  if (e == ESP_OK)
    e = i2c_master_transmit(rtc, b, sizeof b, 200);
  uint8_t verify_reg = 4, verify[7] = {0};
  if (e == ESP_OK)
    e = i2c_master_transmit_receive(rtc, &verify_reg, 1, verify, 7, 200);
  rtc_saved_ok = e == ESP_OK && !(verify[0] & 0x80) && verify[6] == b[7] &&
                 verify[5] == b[6];
  xSemaphoreGive(rtc_lock);
  ESP_LOGI("RTC", "NTP writeback: %s", esp_err_to_name(e));
}

void board_rtc_diagnostics(board_rtc_diag_t *out) {
  *out = (board_rtc_diag_t){.present = rtc != NULL, .saved_ok = rtc_saved_ok};
  if (!rtc) {
    out->error = ESP_ERR_NOT_FOUND;
    return;
  }
  uint8_t reg = 0, raw[11] = {0};
  xSemaphoreTake(rtc_lock, portMAX_DELAY);
  esp_err_t e = i2c_master_transmit_receive(rtc, &reg, 1, raw, sizeof raw, 200);
  xSemaphoreGive(rtc_lock);
  out->error = e;
  if (e == ESP_OK) {
    out->control = raw[0];
    out->seconds = raw[4];
    out->oscillator_stop = (raw[4] & 0x80) != 0;
  }
}
