idf_component_register(
    SRCS "phone_input_service.cpp"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_server esp_netif esp_timer
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
