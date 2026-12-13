idf_component_register(SRCS "screen.c" "detailed_screen.c" "minimal_screen.c" "map_screen.c" "route_screen.c" "helper.c" "ride_screens.c" "gps_screen.c"
                       INCLUDE_DIRS "."
                       REQUIRES u8g2 u8g2_hal esp_timer ui_text map navigation)
