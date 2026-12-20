// A.R.M.O.R. screens - the board code of the Guition JC1060P470C: backlight, MIPI-DSI screen, LVGL, the I2C bus and the touch. The screen and bus settings are the ones of the solar
// screen of the family (new panel by default). The start-up commands of the NEW panel (V2) are the table of panel_init_new.h; the OLD panel uses the default table of the component.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "p4_board.h"

#include <stdio.h>
#include <string.h>

#include "board_p4_jc1060.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_lcd_jd9165.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#if !CONFIG_ARMOR_LCD_PANEL_OLD
#include "panel_init_new.h"
#endif

static const char* TAG = "board";

static esp_lcd_panel_handle_t s_panel = NULL;
static esp_lcd_panel_io_handle_t s_panel_io = NULL;
static i2c_master_bus_handle_t s_i2c = NULL;

// ---- backlight ----
void board_backlight(int percent) {
#if CONFIG_ARMOR_LCD_BACKLIGHT_GPIO >= 0
  static bool ready = false;
  if (!ready) {
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_10_BIT, .timer_num = LEDC_TIMER_0, .freq_hz = 20000, .clk_cfg = LEDC_AUTO_CLK};   // 20 kHz like the maker's program: 5 kHz can beat with the picture
    const ledc_channel_config_t channel = {
        .gpio_num = CONFIG_ARMOR_LCD_BACKLIGHT_GPIO, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0, .duty = 0, .hpoint = 0};
    if (ledc_timer_config(&timer) != ESP_OK || ledc_channel_config(&channel) != ESP_OK) {
      ESP_LOGE(TAG, "backlight: the PWM on GPIO%d could not be set up", CONFIG_ARMOR_LCD_BACKLIGHT_GPIO);
      return;
    }
    ready = true;
  }
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
#if CONFIG_ARMOR_LCD_BACKLIGHT_INVERT
  percent = 100 - percent;
#endif
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, (1023 * percent) / 100);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
#else
  (void)percent;
#endif
}

// ---- screen ----
esp_err_t board_display_start(void) {
  esp_ldo_channel_handle_t power = NULL;
  const esp_ldo_channel_config_t ldo = {.chan_id = P4_DSI_LDO_CHANNEL, .voltage_mv = P4_DSI_LDO_MV};
  ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&ldo, &power), TAG, "the regulator of the display interface");

  esp_lcd_dsi_bus_handle_t bus = NULL;
  // The reference clock of the PHY of the bus is named, as the maker's own program for the chip revision 3 does: a bare 0 leaves it to the driver, which chose another one than the maker.
#if CONFIG_ESP32P4_SELECTS_REV_LESS_V3
  const mipi_dsi_phy_clock_source_t phy_clock = MIPI_DSI_PHY_PLLREF_CLK_SRC_DEFAULT_LEGACY;
#else
  const mipi_dsi_phy_clock_source_t phy_clock = MIPI_DSI_PHY_PLLREF_CLK_SRC_DEFAULT;
#endif
  const esp_lcd_dsi_bus_config_t bus_config = {.bus_id = 0, .num_data_lanes = 2, .phy_clk_src = phy_clock, .lane_bit_rate_mbps = CONFIG_ARMOR_LCD_LANE_MBPS};
  ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bus_config, &bus), TAG, "the MIPI-DSI bus");

  const esp_lcd_dbi_io_config_t io_config = {.virtual_channel = 0, .lcd_cmd_bits = 8, .lcd_param_bits = 8};
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(bus, &io_config, &s_panel_io), TAG, "the command channel of the panel");

  static esp_lcd_dpi_panel_config_t dpi = {
      .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
      .dpi_clock_freq_mhz = CONFIG_ARMOR_LCD_DPI_CLOCK_MHZ,
      .virtual_channel = 0,
      .pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB565,
      .num_fbs = 1,
      .video_timing =
          {
              .h_size = P4_SCREEN_WIDTH,
              .v_size = P4_SCREEN_HEIGHT,
              .hsync_pulse_width = CONFIG_ARMOR_LCD_HSYNC,
              .hsync_back_porch = CONFIG_ARMOR_LCD_HBP,
              .hsync_front_porch = CONFIG_ARMOR_LCD_HFP,
              .vsync_pulse_width = CONFIG_ARMOR_LCD_VSYNC,
              .vsync_back_porch = CONFIG_ARMOR_LCD_VBP,
              .vsync_front_porch = CONFIG_ARMOR_LCD_VFP,
          },
      .flags.use_dma2d = true,
  };
  static jd9165_vendor_config_t vendor;
#if CONFIG_ARMOR_LCD_PANEL_OLD
  vendor.init_cmds = NULL;   // the default table of the component is the one of the old panel
  vendor.init_cmds_size = 0;
#else
  vendor.init_cmds = kNewPanelInit;
  vendor.init_cmds_size = (uint16_t)(sizeof(kNewPanelInit) / sizeof(kNewPanelInit[0]));
#endif
  vendor.mipi_config.dsi_bus = bus;
  vendor.mipi_config.dpi_config = &dpi;
  const esp_lcd_panel_dev_config_t panel_config = {
      .reset_gpio_num = CONFIG_ARMOR_LCD_RST_GPIO, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB, .bits_per_pixel = 16, .vendor_config = &vendor};
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_jd9165(s_panel_io, &panel_config, &s_panel), TAG, "the panel driver");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "the reset of the panel");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel), TAG, "the start of the panel");

  ESP_LOGI(TAG, "panel started: %d x %d, clock %d MHz, lanes %d Mbps, h %d/%d/%d, v %d/%d/%d, reset GPIO%d", P4_SCREEN_WIDTH, P4_SCREEN_HEIGHT, CONFIG_ARMOR_LCD_DPI_CLOCK_MHZ,
           CONFIG_ARMOR_LCD_LANE_MBPS, CONFIG_ARMOR_LCD_HSYNC, CONFIG_ARMOR_LCD_HBP, CONFIG_ARMOR_LCD_HFP, CONFIG_ARMOR_LCD_VSYNC, CONFIG_ARMOR_LCD_VBP, CONFIG_ARMOR_LCD_VFP,
           CONFIG_ARMOR_LCD_RST_GPIO);
  // A pattern of the interface survives a restart of the chip: a start that does not ask for the bars must still switch them off, or the ones of an earlier start stay on the glass.
  const esp_err_t cleared = esp_lcd_dpi_panel_set_pattern(s_panel, MIPI_DSI_PATTERN_NONE);
  if (cleared != ESP_OK) ESP_LOGW(TAG, "the pattern of the interface could not be cleared: %s", esp_err_to_name(cleared));
#if CONFIG_ARMOR_LCD_TEST_BARS_MS > 0
  if (esp_lcd_dpi_panel_set_pattern(s_panel, MIPI_DSI_PATTERN_BAR_VERTICAL) == ESP_OK) {
    board_backlight(80);
    ESP_LOGI(TAG, "colour bars of the interface for %d ms: if the glass stays dark or shows noise here, the panel table or the timing is wrong", CONFIG_ARMOR_LCD_TEST_BARS_MS);
    vTaskDelay(pdMS_TO_TICKS(CONFIG_ARMOR_LCD_TEST_BARS_MS));
    const esp_err_t off = esp_lcd_dpi_panel_set_pattern(s_panel, MIPI_DSI_PATTERN_NONE);
    if (off != ESP_OK) ESP_LOGW(TAG, "the colour bars could not be switched off: %s", esp_err_to_name(off));
    vTaskDelay(pdMS_TO_TICKS(100));   // the first picture of the screen is drawn only after the interface is back on the frame buffer
  }
#endif
  return ESP_OK;
}

esp_err_t board_lvgl_start(lv_display_t** display) {
  if (s_panel == NULL) return ESP_ERR_INVALID_STATE;
  lvgl_port_cfg_t port = ESP_LVGL_PORT_INIT_CONFIG();
  port.task_stack = 16384;
  ESP_RETURN_ON_ERROR(lvgl_port_init(&port), TAG, "the LVGL task");
  const lvgl_port_display_cfg_t config = {
      .io_handle = s_panel_io,
      .panel_handle = s_panel,
      .buffer_size = P4_SCREEN_WIDTH * 100,
      .double_buffer = true,
      .hres = P4_SCREEN_WIDTH,
      .vres = P4_SCREEN_HEIGHT,
      .color_format = LV_COLOR_FORMAT_RGB565,
      .flags = {.buff_spiram = true},
  };
  const lvgl_port_display_dsi_cfg_t dsi = {.flags = {.avoid_tearing = false}};
  *display = lvgl_port_add_disp_dsi(&config, &dsi);
  return *display != NULL ? ESP_OK : ESP_FAIL;
}

// ---- I2C and touch ----
esp_err_t board_i2c_start(char* found, size_t size) {
  snprintf(found, size, "none");
  const i2c_master_bus_config_t config = {
      .i2c_port = I2C_NUM_0, .sda_io_num = P4_PIN_I2C_SDA, .scl_io_num = P4_PIN_I2C_SCL, .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true};
  ESP_RETURN_ON_ERROR(i2c_new_master_bus(&config, &s_i2c), TAG, "the I2C bus");
  size_t used = 0;
  for (int address = 0x08; address < 0x78; ++address) {
    if (i2c_master_probe(s_i2c, (uint16_t)address, 20) != ESP_OK) continue;
    ESP_LOGI(TAG, "I2C: a device answers at 0x%02X", address);
    const int written = snprintf(found + used, size - used, "%s0x%02X", used ? " " : "", address);
    if (written < 0 || (size_t)written >= size - used) break;
    used += (size_t)written;
  }
  if (used == 0) ESP_LOGW(TAG, "I2C: nothing answers on SDA %d / SCL %d", P4_PIN_I2C_SDA, P4_PIN_I2C_SCL);
  return ESP_OK;
}

esp_err_t board_touch_start(lv_display_t* display, int* address, lv_indev_t** input) {
  if (s_i2c == NULL || display == NULL) return ESP_ERR_INVALID_STATE;
  int found = 0;
  if (i2c_master_probe(s_i2c, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS, 50) == ESP_OK) found = ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS;
  else if (i2c_master_probe(s_i2c, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP, 50) == ESP_OK) found = ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP;
  if (found == 0) {
    ESP_LOGW(TAG, "touch: no GT911 at 0x5D or 0x14");
    return ESP_ERR_NOT_FOUND;
  }
  esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
  io_config.dev_addr = (uint32_t)found;
  io_config.scl_speed_hz = 400000;
  esp_lcd_panel_io_handle_t io = NULL;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(s_i2c, &io_config, &io), TAG, "the touch channel");
  const esp_lcd_touch_config_t config = {
      .x_max = CONFIG_ARMOR_TOUCH_WIDTH,
      .y_max = CONFIG_ARMOR_TOUCH_HEIGHT,
      .rst_gpio_num = CONFIG_ARMOR_TOUCH_RST_GPIO,
      .int_gpio_num = CONFIG_ARMOR_TOUCH_INT_GPIO,
      .flags = {
#ifdef CONFIG_ARMOR_TOUCH_SWAP_XY
          .swap_xy = 1,
#endif
#ifdef CONFIG_ARMOR_TOUCH_MIRROR_X
          .mirror_x = 1,
#endif
#ifdef CONFIG_ARMOR_TOUCH_MIRROR_Y
          .mirror_y = 1,
#endif
      },
  };
  esp_lcd_touch_handle_t touch = NULL;
  ESP_RETURN_ON_ERROR(esp_lcd_touch_new_i2c_gt911(io, &config, &touch), TAG, "the touch controller");
  const lvgl_port_touch_cfg_t port = {.disp = display, .handle = touch};
  lv_indev_t* pointer = lvgl_port_add_touch(&port);
  if (pointer == NULL) return ESP_FAIL;
  if (input != NULL) *input = pointer;
  *address = found;
  ESP_LOGI(TAG, "touch: GT911 at 0x%02X, set up for %d x %d", found, CONFIG_ARMOR_TOUCH_WIDTH, CONFIG_ARMOR_TOUCH_HEIGHT);
  return ESP_OK;
}

i2c_master_bus_handle_t board_i2c_bus(void) { return s_i2c; }
