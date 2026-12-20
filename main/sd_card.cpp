// ARMOR-NODE-HMI - the microSD card (see sd_card.hpp). NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "sd_card.hpp"

#include <atomic>
#include <cerrno>
#include <cstddef>

#include "driver/sdmmc_host.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "core/sd_plan.hpp"
#include "sd_pwr_ctrl_interface.h"
#include "sdmmc_cmd.h"
#include "sdmmc_share.h"

namespace armor::sdcard {
namespace {

constexpr const char* TAG = "sdcard";
constexpr int kLdoChannel = 4;
constexpr int kIoMillivolts = 3300;   // the pins of slot 0 at 3.3 V: the voltage the card starts at, and the one asked by the driver at every init
constexpr int kTurnMs = 1000;

std::mutex g_files;                   // held by whoever uses the files, and to mount or unmount
std::mutex g_status_lock;
Status g_status;                      // under g_status_lock
sdmmc_card_t* g_card = nullptr;       // under g_files
bool (*g_wanted)() = nullptr;
std::atomic<bool> g_asked{false};     // ask(), taken by the task
std::atomic<bool> g_used{false};      // a use of the card went well
std::atomic<bool> g_use_failed{false};// a use of the card failed: it is let go

// The power of the pins: the LDO channel is taken once, at 3.3 V, and kept. The driver of ESP-IDF takes it at 0 V and warns; this one gives the voltage from the start.
sd_pwr_ctrl_drv_t g_power_driver{};
sd_pwr_ctrl_handle_t g_power = nullptr;

esp_err_t set_io_voltage(void* context, int millivolts) {
  return esp_ldo_channel_adjust_voltage(static_cast<esp_ldo_channel_handle_t>(context), millivolts);
}

bool power_ready() {
  if (g_power != nullptr) return true;
  esp_ldo_channel_config_t ldo{};
  ldo.chan_id = kLdoChannel;
  ldo.voltage_mv = kIoMillivolts;
  ldo.flags.adjustable = 1;   // the driver may lower it for the fast modes
  esp_ldo_channel_handle_t channel = nullptr;
  if (esp_ldo_acquire_channel(&ldo, &channel) != ESP_OK) {
    ESP_LOGE(TAG, "the power of the pins of the card (LDO %d) could not be taken", kLdoChannel);
    return false;
  }
  g_power_driver.set_io_voltage = set_io_voltage;
  g_power_driver.ctx = channel;
  g_power = &g_power_driver;
  return true;
}

// Every command of the card waits for the link to the radio to finish its transfer.
struct BusHold {
  BusHold() { armor_sdmmc_lock(); }
  ~BusHold() { armor_sdmmc_unlock(); }
  BusHold(const BusHold&) = delete;
  BusHold& operator=(const BusHold&) = delete;
};

std::uint32_t now_ms() { return static_cast<std::uint32_t>(esp_timer_get_time() / 1000); }

void publish(const Status& now) {
  std::lock_guard<std::mutex> guard(g_status_lock);
  g_status = now;
}

State shown() {
  std::lock_guard<std::mutex> guard(g_status_lock);
  return g_status.state;
}

// The radio may have started the controller already: that is not a failure of the card.
esp_err_t host_init() {
  const esp_err_t result = sdmmc_host_init();
  return result == ESP_ERR_INVALID_STATE ? ESP_OK : result;
}

// One way of mounting: bus width and clock. A card that is found but whose sectors time out (0x107) at the full speed is tried again slower and on one data line, because on
// this board the controller is shared with the SDIO link of the ESP32-C6 and a card that answered with 0.1.3 stopped answering at 20 MHz after the lock was added. NOT VERIFIED ON A BOARD.
struct Way {
  int width;
  int khz;
};

bool mount_with(const Way& way) {
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();   // its deinit releases only the slot given (SDMMC_HOST_FLAG_DEINIT_ARG)
  host.slot = SDMMC_HOST_SLOT_0;
  host.max_freq_khz = way.khz;
  host.init = host_init;
  host.pwr_ctrl_handle = g_power;
  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();   // slot 0 uses its fixed pins
  slot.width = static_cast<uint8_t>(way.width);
  slot.cd = SDMMC_SLOT_NO_CD;
  slot.wp = SDMMC_SLOT_NO_WP;
  esp_vfs_fat_sdmmc_mount_config_t config{};
  config.format_if_mount_failed = false;   // a card is never formatted by itself
  config.max_files = 4;
  config.allocation_unit_size = 16 * 1024;
  const BusHold bus;
  const esp_err_t result = esp_vfs_fat_sdmmc_mount(kRoot, &host, &slot, &config, &g_card);
  if (result != ESP_OK) {
    g_card = nullptr;
    ESP_LOGI(TAG, "mount with %d data line(s) at %d kHz: %s", way.width, way.khz, esp_err_to_name(result));
  }
  return result == ESP_OK;
}

bool mount() {
  if (!power_ready()) return false;
  constexpr int kSlowKhz = 5000;   // a card whose sectors time out at full speed is tried again slower and on one data line: the controller is shared with the link to the radio
  static const Way kWays[] = {{4, SDMMC_FREQ_DEFAULT}, {4, kSlowKhz}, {1, kSlowKhz}};
  const std::size_t ways = sizeof kWays / sizeof kWays[0];
  for (std::size_t i = 0; i < ways; ++i) {
    if (mount_with(kWays[i])) {
      if (i > 0) ESP_LOGW(TAG, "card mounted only with %d data line(s) at %d kHz", kWays[i].width, kWays[i].khz);
      return true;
    }
  }
  return false;
}

void unmount() {
  if (g_card == nullptr) return;
  const BusHold bus;
  esp_vfs_fat_sdcard_unmount(kRoot, g_card);
  g_card = nullptr;
}

bool still_there() {
  const BusHold bus;
  return sdmmc_get_status(g_card) == ESP_OK;
}

// One turn with g_files held.
void turn(sdplan::Plan& plan) {
  const std::uint32_t now = now_ms();
  const bool wanted = g_wanted != nullptr && g_wanted();
  if (g_asked.exchange(false) && wanted) plan.ask();
  if (g_used.exchange(false)) plan.used(now);
  if (g_use_failed.exchange(false) && g_card != nullptr) {
    ESP_LOGW(TAG, "the card failed while it was used: released; it is looked for again when it is asked for");
    unmount();
    plan.checked(false, now);
    publish({State::kNoCard, 0, 0});
  }
  switch (plan.next(now, wanted, g_card != nullptr)) {
    case sdplan::Step::kMount:
      if (mount()) {
        ESP_LOGI(TAG, "card mounted");
        plan.mounted(true, now);
        publish({State::kReady, 0, 0});
        refresh_space();
      } else {
        plan.mounted(false, now);
        ESP_LOGI(TAG, "no card%s", plan.tries_left() > 0 ? "" : ": it is looked for again when it is asked for (Card and Updates sections)");
        publish({State::kNoCard, 0, 0});
      }
      return;
    case sdplan::Step::kCheck:
      if (still_there()) {
        plan.checked(true, now);
      } else {
        ESP_LOGW(TAG, "the card stopped answering: released; it is looked for again when it is asked for");
        unmount();
        plan.checked(false, now);
        publish({State::kNoCard, 0, 0});
      }
      return;
    case sdplan::Step::kRelease:
      unmount();
      publish({State::kOff, 0, 0});
      return;
    case sdplan::Step::kWait:
      if (!wanted && shown() != State::kOff) publish({State::kOff, 0, 0});
      else if (wanted && g_card == nullptr && shown() == State::kOff) publish({State::kNoCard, 0, 0});
      return;
  }
}

void task(void*) {
  sdplan::Plan plan(sdplan::Settings{}, now_ms());
  while (true) {
    vTaskDelay(pdMS_TO_TICKS(kTurnMs));
    std::unique_lock<std::mutex> files(g_files, std::try_to_lock);
    if (files.owns_lock()) turn(plan);   // while a file is being moved the card is left alone
  }
}

}  // namespace

void start(bool (*wanted)()) {
  g_wanted = wanted;
  if (xTaskCreate(task, "sdcard", 4096, nullptr, 2, nullptr) != pdPASS) ESP_LOGE(TAG, "the task of the card could not be made");
}

Status status() {
  std::lock_guard<std::mutex> guard(g_status_lock);
  return g_status;
}

void ask() { g_asked.store(true); }

std::unique_lock<std::mutex> lock() { return std::unique_lock<std::mutex>(g_files); }

bool ready() { return g_card != nullptr; }

void refresh_space() {
  std::uint64_t total = 0, free = 0;
  if (g_card == nullptr) return;
  // Only the free space is asked here. A card whose free space cannot be counted (an exFAT card has no stored count: the whole allocation bitmap is read) is
  // kept mounted with the space unknown: letting it go for that left the card unmounted a turn after "card mounted", and the firmware list and the Files page empty.
  const esp_err_t counted = esp_vfs_fat_info(kRoot, &total, &free);
  if (counted != ESP_OK) {
    ESP_LOGW(TAG, "the free space of the card could not be counted (%s, errno %d): the card is kept, the space is shown as unknown", esp_err_to_name(counted), errno);
    publish({State::kReady, 0, 0});
    return;
  }
  g_used.store(true);
  publish({State::kReady, total, free});
}

}  // namespace armor::sdcard
