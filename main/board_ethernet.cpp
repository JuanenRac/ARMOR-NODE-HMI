// ARMOR-NODE-HMI - see board_ethernet.hpp. The pins are the ones of the solar screen of the family (components/p4_board/include/board_p4_jc1060.h).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "board_ethernet.hpp"

#include "esp_log.h"
#include "../components/p4_board/include/board_p4_jc1060.h"

namespace armor {

esp_eth_handle_t ethernet_driver_create() {
  eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
  eth_esp32_emac_config_t emac = ETH_ESP32_EMAC_DEFAULT_CONFIG();
  emac.smi_gpio.mdc_num = P4_PIN_ETH_MDC;
  emac.smi_gpio.mdio_num = P4_PIN_ETH_MDIO;
  emac.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
  emac.clock_config.rmii.clock_gpio = static_cast<emac_rmii_clock_gpio_t>(P4_PIN_ETH_REF_CLK);
  esp_eth_mac_t* mac = esp_eth_mac_new_esp32(&emac, &mac_config);
  eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
  phy_config.phy_addr = P4_ETH_PHY_ADDR;
  phy_config.reset_gpio_num = P4_PIN_ETH_PHY_RST;
  esp_eth_phy_t* phy = esp_eth_phy_new_ip101(&phy_config);
  if (mac == nullptr || phy == nullptr) {
    ESP_LOGE("armor-eth", "the Ethernet driver could not be created");
    return nullptr;
  }
  const esp_eth_config_t config = ETH_DEFAULT_CONFIG(mac, phy);
  esp_eth_handle_t handle = nullptr;
  const esp_err_t error = esp_eth_driver_install(&config, &handle);
  if (error != ESP_OK) {
    ESP_LOGE("armor-eth", "the IP101 does not answer: %s", esp_err_to_name(error));
    return nullptr;
  }
  return handle;
}

}  // namespace armor
