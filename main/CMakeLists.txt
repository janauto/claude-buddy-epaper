file(GLOB BUDDY_SRCS "buddies/*.cpp")
idf_component_register(SRCS "main.cpp" "epd_driver.cpp" "buddy_render.cpp" "persona.cpp"
                            "stats.cpp" "ble_bridge.cpp" "data.cpp" ${BUDDY_SRCS}
                       INCLUDE_DIRS "."
                       REQUIRES driver esp_timer nvs_flash bt json)
