# Build the M5Stack CoreS3-Box factory demo from immutable upstream source.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include(FetchContent)
    FetchContent_Declare(cores3_box_src
        URL https://codeload.github.com/m5stack/CoreS3-Box/tar.gz/5bfae0f56bf370a9ca735e9e9cd10a4d36ceca26
        URL_HASH SHA256=7625b7cdcfe5f9c2a5eea28f60ab2623af9061a0b21a33f2357bb404b09dea2f
        PATCH_COMMAND git apply --no-index --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/esphub.patch")
    FetchContent_GetProperties(cores3_box_src)
    if(NOT cores3_box_src_POPULATED)
        FetchContent_Populate(cores3_box_src)
    endif()

    set(repo "${cores3_box_src_SOURCE_DIR}")
    set(demo "${repo}/examples/factory_demo")
    set(demo_main "${demo}/main")

    # Copy bundled MP3 assets to space-free paths for deterministic EMBED_FILES symbol names.
    set(mp3_canon "${CMAKE_CURRENT_BINARY_DIR}/canon.mp3")
    set(mp3_dance "${CMAKE_CURRENT_BINARY_DIR}/dance_with_me.mp3")
    configure_file("${demo}/spiffs/mp3/Canon.mp3" "${mp3_canon}" COPYONLY)
    configure_file("${demo}/spiffs/mp3/Dance with Me.mp3" "${mp3_dance}" COPYONLY)

    file(GLOB gui_sources
        "${demo_main}/gui/*.c"
        "${demo_main}/gui/font/*.c"
        "${demo_main}/gui/image/*.c"
    )

    set(sources
        "${repo}/components/bsp/src/boards/m5stack_cores3.c"
        "${demo}/components/esp-box/esp-box.c"
        "${demo_main}/main.c"
        "${demo_main}/settings.c"
        "${demo_main}/app/app_fan.c"
        "${demo_main}/app/app_led.c"
        "${demo_main}/app/app_sntp.c"
        "${demo_main}/app/app_sr.c"
        "${demo_main}/app/app_switch.c"
        "${demo_main}/app/app_wifi.c"
        "${demo_main}/app/file_manager.c"
        "${demo_main}/rmaker/app_rmaker.c"
        ${gui_sources}
    )

    set_source_files_properties("${demo_main}/main.c"
        PROPERTIES COMPILE_DEFINITIONS "app_main=cores3_factory_main")

    set(includes
        "${repo}/components/bsp/include"
        "${repo}/components/bsp/src/boards"
        "${demo}/components/esp-box/include"
        "${demo}/components/esp-box/priv_include"
        "${demo_main}"
        "${demo_main}/app"
        "${demo_main}/gui"
        "${demo_main}/rmaker"
    )

    set(embed_files "${mp3_canon}" "${mp3_dance}")
endif()

idf_component_register(
    SRCS ${sources}
    EMBED_FILES ${embed_files}
    PRIV_INCLUDE_DIRS ${includes}
    PRIV_REQUIRES
        eh_agent
        driver
        esp_lcd
        esp_wifi
        esp_netif
        esp_event
        esp_timer
        nvs_flash
        spiffs
        fatfs
        lwip
    WHOLE_ARCHIVE
)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LV_LVGL_H_INCLUDE_SIMPLE)
    target_compile_options(${COMPONENT_LIB} PRIVATE
        -Wno-format
        -Wno-deprecated-declarations
        -Wno-enum-int-mismatch
        -Wno-unused-function
        -Wno-unused-variable
        -Wno-missing-field-initializers
        -Wno-pointer-sign)
endif()
