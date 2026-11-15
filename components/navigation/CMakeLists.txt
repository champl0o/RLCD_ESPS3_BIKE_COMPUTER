idf_component_register(SRCS "navigation.c" "route.c" "route_sd.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES gpx sdcard log freertos)
