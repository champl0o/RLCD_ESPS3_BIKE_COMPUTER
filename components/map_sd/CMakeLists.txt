idf_component_register(SRCS "map_sd.c"
                       INCLUDE_DIRS "."
                       REQUIRES map
                       PRIV_REQUIRES sdcard log heap)
