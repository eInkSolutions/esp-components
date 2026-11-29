idf_component_register(SRCS "e_paper_7in3_cxx.cpp" "EpdFramebuffer.cpp"
                    INCLUDE_DIRS "include"
                    REQUIRES "esp_lcd"
                    PRIV_REQUIRES esp_driver_gpio)
