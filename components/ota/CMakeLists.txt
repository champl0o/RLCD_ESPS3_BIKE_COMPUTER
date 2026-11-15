idf_component_register(SRCS "ota.c"
                       INCLUDE_DIRS "."
                       REQUIRES
                       PRIV_REQUIRES app_update sdcard)
