idf_component_register(
    SRCS "app_main.c"
         "rmaker_model.c"
         "sensor_task.c"
         "cloud_task.c"
         "alert_task.c"
         "control_task.c"
         "ota_task.c"
         "connectivity.c"
         "buttons.c"
         "display_task.c"
         "actuators.c"
    INCLUDE_DIRS ".")
# snprintf() into fixed OLED line buffers is intentional
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-format-truncation)
