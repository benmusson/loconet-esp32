idf_component_register(
    SRCS "loconet_esp32.c"
    INCLUDE_DIRS "."
    REQUIRES driver esp_timer loconet-c
)
