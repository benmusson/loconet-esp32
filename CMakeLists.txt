if(IDF_VERSION_MAJOR GREATER 5 OR (IDF_VERSION_MAJOR EQUAL 5 AND IDF_VERSION_MINOR GREATER_EQUAL 3))
    set(LOCONET_ESP32_DRIVERS esp_driver_uart esp_driver_gpio)
else()
    set(LOCONET_ESP32_DRIVERS driver)
endif()

idf_component_register(
    SRCS "src/loconet_esp32.c"
    INCLUDE_DIRS "src"
    REQUIRES ${LOCONET_ESP32_DRIVERS} esp_timer loconet-c
)
