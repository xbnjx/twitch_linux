cmake_minimum_required(VERSION 3.16)
project(twitch_linux C)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(BUILD_32BIT "Build 32-bit x86 binary" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -fno-math-errno")

if(BUILD_32BIT)
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -m32 -march=i686 -mtune=generic")
  set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -m32")
else()
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -march=x86-64 -mtune=generic")
endif()

add_library(twitch_jansson STATIC
  external/jansson/dump.c external/jansson/error.c external/jansson/hashtable.c
  external/jansson/hashtable_seed.c external/jansson/load.c
  external/jansson/memory.c external/jansson/pack_unpack.c
  external/jansson/strbuffer.c external/jansson/strconv.c
  external/jansson/utf.c external/jansson/value.c external/jansson/version.c)
target_include_directories(twitch_jansson PUBLIC external/jansson)
target_compile_definitions(twitch_jansson PRIVATE HAVE_CONFIG_H)
target_compile_options(twitch_jansson PRIVATE -O2 -Wno-format-truncation)
set_target_properties(twitch_jansson PROPERTIES C_EXTENSIONS OFF)

file(GLOB WEBP_SRC
  external/webp/src/dec/*.c
  external/webp/src/dsp/*.c
  external/webp/src/utils/*.c
)
list(FILTER WEBP_SRC EXCLUDE REGEX "(_msa|_mips|_neon)")
add_library(twitch_webp STATIC ${WEBP_SRC})
target_include_directories(twitch_webp PUBLIC external/webp external/webp/src)
target_compile_definitions(twitch_webp PRIVATE WEBP_EXTERN=extern)
target_compile_options(twitch_webp PRIVATE -O2)

add_executable(${PROJECT_NAME}
  src/main.c
  src/log.c
  src/store.c
  src/platform/psp2_compat.c
  src/platform/vita2d_sdl.c
  src/platform/http_curl.c
  src/platform/vita_https_curl.c
  src/platform/linux_decoder.c
  src/twitch/twitch_api.c
  src/twitch/twitch_auth.c
  src/media/remote_stream.c
  src/media/hls.c
  src/ui/ui.c
  src/ui/touch.c
  src/ui/text_input.c
  src/ui/thumbs.c
  src/ui/rows_view.c
  src/ui/list_screen.c
  src/ui/channel_screen.c
  src/ui/player_screen.c
  src/ui/player_quality_switch.c
  src/ui/login_screen.c
  src/ui/qrcodegen.c
  src/ui/log_screen.c
  src/ui/strings.c
  src/ui/strings_table.c
  src/ui/tr_catalog.c
  src/ui/strings_es.c
  src/ui/strings_en.c
  src/ui/strings_pt.c
  src/ui/strings_de.c
  src/ui/strings_it.c
  src/ui/strings_fr.c
)

target_include_directories(${PROJECT_NAME} PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/include
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/external/webp/src
)

target_compile_options(${PROJECT_NAME} PRIVATE
  -ffunction-sections -fdata-sections
  $<$<CONFIG:Release>:-O2>
)

target_link_options(${PROJECT_NAME} PRIVATE -Wl,--wrap=__isoc23_strtoll)

target_link_libraries(${PROJECT_NAME} PRIVATE
  twitch_jansson
  twitch_webp
  pthread
  dl
  m
)
