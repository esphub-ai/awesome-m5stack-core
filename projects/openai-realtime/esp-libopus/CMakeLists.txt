# Build esp-libopus from immutable upstream submodule (XasWorks/esp-libopus).
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include(FetchContent)
    FetchContent_Declare(esp_libopus_src
        URL https://codeload.github.com/XasWorks/esp-libopus/tar.gz/260b16cc540285e84220c709de1bb2796ea7ec41
        URL_HASH SHA256=d54c0b0eab0530ced668ed3be046ad65317fd08e499cf2f262f61722779ac2ee)
    FetchContent_GetProperties(esp_libopus_src)
    if(NOT esp_libopus_src_POPULATED)
        FetchContent_Populate(esp_libopus_src)
    endif()

    set(d "${esp_libopus_src_SOURCE_DIR}")
    include("${d}/celt_sources.mk")
    include("${d}/opus_sources.mk")
    include("${d}/silk_sources.mk")

    set(opus_srcs "")
    foreach(f ${CELT_SOURCES} ${OPUS_SOURCES} ${SILK_SOURCES} ${SILK_SOURCES_FIXED})
        list(APPEND opus_srcs "${d}/${f}")
    endforeach()

    set(opus_inc "${d}/include")
    set(opus_priv_inc "${d}/celt" "${d}/silk" "${d}/silk/fixed" "${d}/src")
endif()

idf_component_register(
    SRCS ${opus_srcs}
    INCLUDE_DIRS ${opus_inc}
    PRIV_INCLUDE_DIRS ${opus_priv_inc}
)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_options(${COMPONENT_LIB} PRIVATE
        -DHAVE_ALLOCA_H
        -DHAVE_LRINT
        -DHAVE_LRINTF
        -DFIXED_POINT
        -DDISABLE_FLOAT_API
        -DHAVE_MEMORY_H
        -DUSE_ALLOCA
        -DOPUS_BUILD
        -O2
        -Wno-error=maybe-uninitialized
        -Wno-error=stringop-overread)
endif()
