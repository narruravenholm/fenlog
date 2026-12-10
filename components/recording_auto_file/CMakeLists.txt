idf_component_register(
    SRCS "recording_auto_file.cpp"
    INCLUDE_DIRS "include"
    REQUIRES feature_flags gemini_service recording_archive_service topic_service
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
