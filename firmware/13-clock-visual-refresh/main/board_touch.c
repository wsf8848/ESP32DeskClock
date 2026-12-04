// 现代I2C1独立于RTC的I2C0；按用户原厂CST3530/CST328协议读取。
#include "board_touch.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t dev;
static int controller;
static uint32_t events;
int board_touch_controller(void) { return controller; }
uint32_t board_touch_events(void) { return events; }
static esp_err_t write_reg(uint32_t reg, int len) {
  uint8_t b[4];
  for (int i = 0; i < len; i++)
    b[i] = reg >> (8 * (len - i - 1));
  return i2c_master_transmit(dev, b, len, 30);
}
static esp_err_t read_reg(uint32_t reg, int len, uint8_t *data, int size) {
  uint8_t b[4];
  for (int i = 0; i < len; i++)
    b[i] = reg >> (8 * (len - i - 1));
  return i2c_master_transmit_receive(dev, b, len, data, size, 30);
}
void board_touch_init(void) {
  gpio_config_t c = {.pin_bit_mask = 1ULL << 2, .mode = GPIO_MODE_OUTPUT};
  gpio_config(&c);
  gpio_set_level(2, 0);
  vTaskDelay(pdMS_TO_TICKS(15));
  gpio_set_level(2, 1);
  vTaskDelay(pdMS_TO_TICKS(80));
  i2c_master_bus_config_t cfg = {.i2c_port = I2C_NUM_1,
                                 .sda_io_num = 1,
                                 .scl_io_num = 3,
                                 .clk_source = I2C_CLK_SRC_DEFAULT,
                                 .glitch_ignore_cnt = 7,
                                 .flags.enable_internal_pullup = true};
  if (i2c_new_master_bus(&cfg, &bus) != ESP_OK)
    return;
  int address = 0;
  if (i2c_master_probe(bus, 0x58, 60) == ESP_OK) {
    address = 0x58;
    controller = 3530;
  } else if (i2c_master_probe(bus, 0x1a, 60) == ESP_OK) {
    address = 0x1a;
    controller = 328;
  }
  if (!address) {
    ESP_LOGW("TOUCH", "No controller detected; display still operational");
    return;
  }
  i2c_device_config_t dc = {.device_address = address, .scl_speed_hz = 100000};
  if (i2c_master_bus_add_device(bus, &dc, &dev) != ESP_OK) {
    controller = 0;
    return;
  }
  if (controller == 328)
    write_reg(0xD109, 2);
  ESP_LOGI("TOUCH", "Detected CST%d, landscape x=319-native_y y=native_x",
           controller);
}
bool board_touch_read(int *x, int *y) {
  if (!dev)
    return false;
  int raw_x = 0, raw_y = 0;
  if (controller == 3530) {
    uint8_t b[9] = {0};
    if (read_reg(0xD0070000, 4, b, 9) != ESP_OK)
      return false;
    write_reg(0xD00002AB, 4);
    if (!(b[3] & 15) || !(b[8] & 0xf0))
      return false;
    raw_x = ((b[7] & 15) << 8) | b[4];
    raw_y = ((b[7] & 0xf0) << 4) | b[5];
  } else {
    uint8_t count = 0, b[5] = {0};
    if (read_reg(0xD005, 2, &count, 1) != ESP_OK || !(count & 15))
      return false;
    if (read_reg(0xD000, 2, b, 5) != ESP_OK)
      return false;
    uint8_t clear[] = {0xd0, 0x05, 0};
    i2c_master_transmit(dev, clear, 3, 30);
    raw_x = (b[1] << 4) | ((b[3] >> 4) & 15);
    raw_y = (b[2] << 4) | (b[3] & 15);
  }
  if (raw_x >= 240 || raw_y >= 320)
    return false;
#ifdef CONFIG_CLOCK_LCD_ROTATE_180
  *x = raw_y;
  *y = 239 - raw_x;
#else
  *x = 319 - raw_y;
  *y = raw_x;
#endif
  events++;
  return true;
}
