// ARMOR-NODE-HMI - the board's pins: no GPIO has two functions, and the screen is the one the user interface is drawn for.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <set>
#include <string>

#include "../core/board_s3.hpp"
#include "check.hpp"

int main() {
  using namespace armor;
  CHECK(board::kHasEthernet);
  CHECK(std::string(board::kId) == "jc1060-rev3");   // without the build's sdkconfig: the revision of the default image
  CHECK(std::string(board::kName) == "Guition JC1060P470C");
  CHECK(board::kLcdWidth == 1024 && board::kLcdHeight == 600);
  CHECK(board::kAudioSampleRate == 16000);

  const int pins[] = {P4_PIN_I2C_SDA, P4_PIN_I2C_SCL, P4_PIN_ETH_MDC, P4_PIN_ETH_MDIO, P4_PIN_ETH_PHY_RST, P4_PIN_ETH_REF_CLK, P4_PIN_ETH_TXD0, P4_PIN_ETH_TXD1, P4_PIN_ETH_TX_EN,
                      P4_PIN_ETH_RXD0, P4_PIN_ETH_RXD1, P4_PIN_ETH_CRS_DV, P4_PIN_C6_CLK, P4_PIN_C6_CMD, P4_PIN_C6_D0, P4_PIN_C6_D1, P4_PIN_C6_D2, P4_PIN_C6_D3, P4_PIN_C6_RESET,
                      P4_PIN_I2S_MCLK, P4_PIN_I2S_BCLK, P4_PIN_I2S_WS, P4_PIN_I2S_DOUT, P4_PIN_I2S_DIN, P4_PIN_AMPLIFIER};
  std::set<int> seen;
  for (int gpio : pins) {
    CHECK(gpio >= 0 && gpio <= 54);
    CHECK(seen.insert(gpio).second);
  }
  CHECK(seen.count(23) == 0);   // the default pin of the backlight (a setting of the build)
  FINISH("board");
}
