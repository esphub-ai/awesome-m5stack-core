# Build libsrtp from immutable upstream submodules (sepfy/esp_ports + sepfy/libsrtp).
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    include(FetchContent)
    FetchContent_Declare(srtp_port_src
        URL https://codeload.github.com/sepfy/esp_ports/tar.gz/f39a4a2c70a4b7d09f9f852a58b5ea39b9c1182c
        URL_HASH SHA256=f626cfeff612058eb027027c03e74fd643c074e1a7839c31b684f52ed5b4aee6)
    FetchContent_Declare(libsrtp_src
        URL https://codeload.github.com/sepfy/libsrtp/tar.gz/305fe7e72f646f8af71f39af7477fbaa0fc00102
        URL_HASH SHA256=ac38efccc283022e9d470834ff7b38b5864301dcde97a2fb33cfbe907dbf25c6)
    foreach(dep srtp_port_src libsrtp_src)
        FetchContent_GetProperties(${dep})
        if(NOT ${dep}_POPULATED)
            FetchContent_Populate(${dep})
        endif()
    endforeach()

    set(p "${srtp_port_src_SOURCE_DIR}")
    set(d "${libsrtp_src_SOURCE_DIR}")
    set(srtp_srcs
        "${d}/srtp/ekt.c"
        "${d}/srtp/srtp.c"
        "${d}/crypto/cipher/cipher.c"
        "${d}/crypto/cipher/null_cipher.c"
        "${d}/crypto/cipher/aes.c"
        "${d}/crypto/cipher/aes_icm.c"
        "${d}/crypto/hash/auth.c"
        "${d}/crypto/hash/null_auth.c"
        "${d}/crypto/hash/hmac.c"
        "${d}/crypto/hash/sha1.c"
        "${d}/crypto/kernel/alloc.c"
        "${d}/crypto/kernel/crypto_kernel.c"
        "${d}/crypto/kernel/err.c"
        "${d}/crypto/kernel/key.c"
        "${d}/crypto/math/datatypes.c"
        "${d}/crypto/math/stat.c"
        "${d}/crypto/replay/rdb.c"
        "${d}/crypto/replay/rdbx.c"
        "${d}/crypto/replay/ut_sim.c"
    )
    set(srtp_inc
        "${p}/esp-port"
        "${d}/include"
        "${d}/crypto/include"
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
