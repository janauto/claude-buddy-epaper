file(GLOB BUDDY_SRCS "buddies/*.cpp")
idf_component_register(SRCS "main.cpp" "epd_driver.cpp" "buddy_render.cpp" "persona.cpp" ${BUDDY_SRCS}
                       INCLUDE_DIRS ".")
