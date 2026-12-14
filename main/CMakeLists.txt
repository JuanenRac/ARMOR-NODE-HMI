# ARMOR-NODE-HMI main component: the shared node firmware (network, settings store, web server, Bluetooth, broker), the screen, the sound and the link to the server.
# Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
file(GLOB ARMOR_FONTS "${CMAKE_CURRENT_LIST_DIR}/fonts/*.c")
set(ARMOR_SOURCES "api_shared.cpp" "chip_temp.cpp" "app_main.cpp" "audio.cpp" "ble_provision.cpp" "clock_sync.cpp" "board_io.cpp" "board_ethernet.cpp" "p4_mac.cpp" "display.cpp" "emblem.cpp" "entropy.cpp" "event_store.cpp" "gateway_rescue.cpp" "screen_watchdog.cpp" "github_update.cpp" "store_client.cpp" "log_buffer.cpp" "node_guard.cpp" "power_watch.cpp" "psram_mem.cpp" "req_watch.cpp" "rtc.cpp" "task_health.cpp" "node_health.cpp" "node_control.cpp" "node_diag.cpp" "improv_serial.cpp" "mqtt_link.cpp" "network.cpp"
                  "node_store.cpp" "secret_vault.cpp" "server_link.cpp" "screen_net.cpp" "tls_cert.cpp" "ui.cpp" "ui_network.cpp" "settings_ui.cpp" "voice.cpp" "wake_tflite_runtime.cpp" "web_server.cpp" "sd_card.cpp" "sdmmc_share.c" "local_update.cpp" "settings_file.cpp" ${ARMOR_FONTS})
set(ARMOR_REQUIRES driver esp_adc esp_driver_sdmmc sdmmc fatfs vfs esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_event esp_eth esp_netif esp_timer esp_wifi p4_board esp_http_server esp_https_server esp_http_client esp-tls
                   app_update esp_partition esp_app_format mbedtls bootloader_support mqtt nvs_flash lwip esp_hw_support esp_system efuse heap log esp_lcd esp_psram spi_flash espcoredump esp_driver_tsens spiffs esp_hosted)
idf_component_register(SRCS ${ARMOR_SOURCES}
                       INCLUDE_DIRS "." ".."
                       REQUIRES ${ARMOR_REQUIRES})
# a chip with no radio has no Wi-Fi address of its own: main/p4_mac.cpp answers with the factory one
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_read_mac" "-u __wrap_esp_read_mac")
# LVGL calls these of display.cpp (CONFIG_LV_USE_CUSTOM_MALLOC): the linker has to take them before it looks for them
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u lv_mem_init")
# the restart esp_hosted makes when its link to the radio fails goes through app_main.cpp, which notes it first
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=eh_host_port_restart_host")
# the transfers of the link to the radio and the sectors of the microSD card take the one lock of the shared SDMMC controller (sdmmc_share.c)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=eh_host_port_sdio_card_init" "-Wl,--wrap=eh_host_port_sdio_read_reg" "-Wl,--wrap=eh_host_port_sdio_write_reg"
                      "-Wl,--wrap=eh_host_port_sdio_read_block" "-Wl,--wrap=eh_host_port_sdio_write_block" "-Wl,--wrap=sdmmc_read_sectors" "-Wl,--wrap=sdmmc_write_sectors")

# The web page (panel/) is compressed at configure time and embedded in the firmware: an update of the firmware updates the page.
set(ARMOR_PANEL_DIR "${PROJECT_DIR}/panel")
set(ARMOR_PANEL_OUT "${CMAKE_CURRENT_BINARY_DIR}/panel")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(COMMAND ${Python3_EXECUTABLE} "${PROJECT_DIR}/tools/pack_panel.py" "${ARMOR_PANEL_DIR}" "${ARMOR_PANEL_OUT}" RESULT_VARIABLE ARMOR_PACK_RESULT)
if(NOT ARMOR_PACK_RESULT EQUAL 0)
  message(FATAL_ERROR "tools/pack_panel.py failed")
endif()
set_property(DIRECTORY "${COMPONENT_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ARMOR_PANEL_DIR}/text.js")
foreach(asset index.html app.js style.css)
  set_property(DIRECTORY "${COMPONENT_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ARMOR_PANEL_DIR}/${asset}")
  target_add_binary_data(${COMPONENT_LIB} "${ARMOR_PANEL_OUT}/${asset}.gz" BINARY)
endforeach()

# A CA certificate for mqtts:// is embedded when the operator puts one at certs/ca.pem (never committed: it is git-ignored).
if(EXISTS "${PROJECT_DIR}/certs/ca.pem")
  target_add_binary_data(${COMPONENT_LIB} "${PROJECT_DIR}/certs/ca.pem" TEXT)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE ARMOR_MQTT_HAS_CA=1)
endif()

# The interpreter of the wake word model (TFLite Micro) is compiled only on request: cmake -DARMOR_WAKE_TFLITE=ON, with the component espressif/esp-tflite-micro added to main/idf_component.yml.
option(ARMOR_WAKE_TFLITE "Compile the TFLite Micro interpreter of the wake word model" OFF)
if(ARMOR_WAKE_TFLITE)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE ARMOR_WAKE_TFLITE=1)
endif()
