idf_component_register(
    SRCS
        medo_interpreter.c
        medo_eval.c
        medo_types.c
        medo_builtins.c
        medo_hw_libs.c
        medo_ast_load.c
    INCLUDE_DIRS "."
    PRIV_REQUIRES ring0_kernel esp_driver_gpio
)
