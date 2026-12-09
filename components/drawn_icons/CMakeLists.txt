idf_component_register(
    SRCS "drawn_icons.cpp"
    INCLUDE_DIRS "include"
    REQUIRES project_assets
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
