cmake_minimum_required(VERSION 3.25)
project(chat_gpt_xbox C)

if(NOT XSDK OR NOT COMMAND xsdk_add_xex)
    message(FATAL_ERROR
        "Configure com -DCMAKE_TOOLCHAIN_FILE=<xsdk>/cmake/xsdk.cmake e "
        "-DXSDK_TOOLCHAIN=<toolchain>; consulte console/README.md.")
endif()

set(MBEDTLS_XENON_DIR "" CACHE PATH "Diretorio do mbedtls-xenon")
set(CURL_XENON_DIR "" CACHE PATH "Diretorio do curl-xenon")
foreach(dependency MBEDTLS_XENON_DIR CURL_XENON_DIR)
    if(NOT EXISTS "${${dependency}}/CMakeLists.txt")
        message(FATAL_ERROR "Defina ${dependency} para a fonte oficial da dependencia; consulte console/README.md.")
    endif()
endforeach()

# O port oficial fornece seus parametros de configuracao de TLS aos dependentes.
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${MBEDTLS_XENON_DIR}" mbedtls)
set(MBEDTLS_INCLUDE_DIR "${MBEDTLS_XENON_DIR}/include" CACHE PATH "")
set(MBEDTLS_LIBRARY mbedtls CACHE STRING "")
set(MBEDX509_LIBRARY mbedx509 CACHE STRING "")
set(MBEDCRYPTO_LIBRARY mbedcrypto CACHE STRING "")
set(CURL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
add_subdirectory("${CURL_XENON_DIR}" curl)

add_executable(chat_gpt src/main.c src/client.c third_party/cjson/cJSON.c)
target_include_directories(chat_gpt PRIVATE src third_party/cjson)
target_link_libraries(chat_gpt PRIVATE CURL::libcurl mbedtls)
set_target_properties(chat_gpt PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS ON)
target_compile_options(chat_gpt PRIVATE -Wall -Wextra)
xsdk_add_xex(chat_gpt TITLE_ID 0x43475836 NAME "Chat GPT Xbox 360" VERSION 0.1.0.0)
