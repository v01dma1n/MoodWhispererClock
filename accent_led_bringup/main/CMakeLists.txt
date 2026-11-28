# accent_led_bringup app.

idf_component_register(
    SRCS
        "app_main.cpp"
    INCLUDE_DIRS
        "."
)

target_compile_options(${COMPONENT_LIB} PUBLIC -std=gnu++17)
