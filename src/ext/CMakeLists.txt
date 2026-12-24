# olAAF REAPER extension: reaper_olaaf.dll / .dylib / .so

set(EXT_SRC main.cpp progress.cpp native_window.cpp theme.cpp logo.cpp fonts.cpp round.cpp update.cpp errorlog.cpp
    system_open.cpp clipboard.cpp)
file(GLOB WINDOW_SRC CONFIGURE_DEPENDS window/*.cpp) # the start window and the import window, one file per part
file(GLOB REAPER_SRC CONFIGURE_DEPENDS reaper/*.cpp) # everything that uses REAPER's API, except the entry point
list(APPEND EXT_SRC ${WINDOW_SRC} ${REAPER_SRC})
if(WIN32 OR APPLE)
  list(APPEND EXT_SRC fonts_data.cpp) # Mulish and Red Hat Mono, embedded
endif()
set(SWELL ${PROJECT_SOURCE_DIR}/third_party/reaper-sdk/WDL/swell)
if(APPLE)
  list(APPEND EXT_SRC ${SWELL}/swell-modstub.mm)
  set_source_files_properties(${SWELL}/swell-modstub.mm PROPERTIES COMPILE_FLAGS "-x objective-c++")
elseif(UNIX)
  list(APPEND EXT_SRC ${SWELL}/swell-modstub-generic.cpp)
endif()
add_library(reaper_olaaf MODULE ${EXT_SRC})
target_link_libraries(reaper_olaaf PRIVATE olaaf_core)
# reaper_plugin.h finds "../WDL/swell/swell.h" next to it on mac/linux
target_include_directories(reaper_olaaf PRIVATE ${PROJECT_SOURCE_DIR}/third_party/reaper-sdk/sdk)
set_target_properties(reaper_olaaf PROPERTIES PREFIX "" CXX_VISIBILITY_PRESET hidden)

if(NOT WIN32)
  target_compile_definitions(reaper_olaaf PRIVATE SWELL_PROVIDED_BY_APP)
else()
  target_link_libraries(reaper_olaaf PRIVATE shell32 ole32 gdi32 gdiplus winhttp comdlg32)
endif()

if(APPLE)
  set_target_properties(reaper_olaaf PROPERTIES SUFFIX ".dylib")
  target_link_options(reaper_olaaf PRIVATE -undefined dynamic_lookup)
  target_link_libraries(reaper_olaaf PRIVATE "-framework AppKit" "-framework CoreText" "-framework CoreGraphics")
elseif(UNIX)
  set_target_properties(reaper_olaaf PROPERTIES SUFFIX ".so")
  target_link_libraries(reaper_olaaf PRIVATE pthread dl)
  # Why (2026-12-23, bug, PR 5): a source file missing from the list above linked without an error on Linux and would
  # only have failed inside REAPER. Now the build stops, as it does on Windows.
  target_link_options(reaper_olaaf PRIVATE -Wl,--no-undefined)
endif()

# update check over HTTPS: WinHTTP on Windows, the system libcurl on macOS (and Linux, if present)
if(APPLE)
  target_link_libraries(reaper_olaaf PRIVATE curl)
  target_compile_definitions(reaper_olaaf PRIVATE OLAAF_HAVE_CURL)
elseif(UNIX)
  find_package(CURL QUIET)
  if(CURL_FOUND)
    target_link_libraries(reaper_olaaf PRIVATE CURL::libcurl)
    target_compile_definitions(reaper_olaaf PRIVATE OLAAF_HAVE_CURL)
  endif()
endif()

# a check run by the GitHub build: downloads a released installer the way the update note does
add_executable(olaaf_update_test ../../tests/update_download.cpp update.cpp system_open.cpp)
set_target_properties(olaaf_update_test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
if(WIN32)
  target_link_libraries(olaaf_update_test PRIVATE winhttp shell32)
  target_compile_definitions(olaaf_update_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
elseif(APPLE)
  target_link_libraries(olaaf_update_test PRIVATE curl)
  target_compile_definitions(olaaf_update_test PRIVATE OLAAF_HAVE_CURL)
else()
  if(CURL_FOUND)
    target_link_libraries(olaaf_update_test PRIVATE CURL::libcurl)
    target_compile_definitions(olaaf_update_test PRIVATE OLAAF_HAVE_CURL)
  endif()
  target_link_libraries(olaaf_update_test PRIVATE pthread)
endif()
