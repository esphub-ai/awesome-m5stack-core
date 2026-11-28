# Build libsrtp from immutable upstream submodule (sepfy/esp_ports).
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include(FetchContent)
    FetchContent_Declare(srtp_src
        URL https://codeload.github.com/sepfy/esp_ports/tar.gz/f39a4a2c70a4b7d09f9f852a58b5ea39b9c1182c
        URL_HASH SHA256=f626cfeff612058eb027027c03e74fd643c074e1a7839c31b684f52ed5b4aee6)
    FetchContent_GetProperties(srtp_src)
    if(NOT srtp_src_POPULATED)
        FetchContent_Populate(srtp_src)
    endif()

    set(d "${srtp_src_SOURCE_DIR}")
    set(srtp_srcs
        "${d}/libsrtp/srtp/ekt.c"
        "${d}/libsrtp/srtp/srtp.c"
        "${d}/libsrtp/crypto/cipher/cipher.c"
        "${d}/libsrtp/crypto/cipher/null_cipher.c"
        "${d}/libsrtp/crypto/cipher/aes.c"
        "${d}/libsrtp/crypto/cipher/aes_icm.c"
        "${d}/libsrtp/crypto/hash/auth.c"
        "${d}/libsrtp/crypto/hash/null_auth.c"
        "${d}/libsrtp/crypto/hash/hmac.c"
        "${d}/libsrtp/crypto/hash/sha1.c"
        "${d}/libsrtp/crypto/kernel/alloc.c"
        "${d}/libsrtp/crypto/kernel/crypto_kernel.c"
        "${d}/libsrtp/crypto/kernel/err.c"
        "${d}/libsrtp/crypto/kernel/key.c"
        "${d}/libsrtp/crypto/math/datatypes.c"
        "${d}/libsrtp/crypto/math/stat.c"
        "${d}/libsrtp/crypto/replay/rdb.c"
        "${d}/libsrtp/crypto/replay/rdbx.c"
        "${d}/libsrtp/crypto/replay/ut_sim.c"
    )
    set(srtp_inc
        "${d}/esp-port"
        "${d}/libsrtp/include"
        "${d}/libsrtp/crypto/include"
    )
endif()

idf_component_register(
    SRCS ${srtp_srcs}
    INCLUDE_DIRS ${srtp_inc}
)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC HAVE_CONFIG_H)
    target_compile_options(${COMPONENT_LIB} PRIVATE
        -Wno-error=incompatible-pointer-types
        -Wno-maybe-uninitialized)
endif()
