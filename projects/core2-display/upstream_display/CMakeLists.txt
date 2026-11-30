if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include(FetchContent)
    FetchContent_Declare(esp_bsp_source
        URL https://codeload.github.com/espressif/esp-bsp/tar.gz/f41dbaa49e8943cf273abcd74297341d3791a869
        URL_HASH SHA256=60393c666586f49ff778323c2c59b802f8385164a411932b77d73e611887fd48)
    FetchContent_GetProperties(esp_bsp_source)
    if(NOT esp_bsp_source_POPULATED)
        FetchContent_Populate(esp_bsp_source)
    endif()
    set(demo "${esp_bsp_source_SOURCE_DIR}/examples/display/main")
    set(sources "${demo}/main.c" "${demo}/lvgl_demo_ui.c")
    set_source_files_properties("${demo}/main.c" PROPERTIES COMPILE_DEFINITIONS app_main=core2_display_main)
endif()

idf_component_register(SRCS ${sources} PRIV_REQUIRES log)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(images "${CMAKE_CURRENT_BINARY_DIR}/images")
    file(MAKE_DIRECTORY "${images}")
    foreach(asset esp_logo esp_text)
        lvgl_port_create_c_image("${demo}/images/${asset}.png" "${images}" "ARGB8888" "NONE")
    endforeach()
    lvgl_port_add_images(${COMPONENT_LIB} "${images}/")
endif()
