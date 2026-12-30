cmake_minimum_required(VERSION 3.21)
set(CMAKE_CONFIGURATION_TYPES Debug Release)
project(Meowlink VERSION 0.1.0 LANGUAGES C CXX)

set(CEF_METADATA_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cef.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CEF_METADATA_FILE}")
file(READ "${CEF_METADATA_FILE}" CEF_METADATA)
string(JSON CEF_VERSION GET "${CEF_METADATA}" version)
set(CEF_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.deps/cef_binary_${CEF_VERSION}_windows64")
if(NOT EXISTS "${CEF_ROOT}/cmake/FindCEF.cmake")
  message(FATAL_ERROR "CEF distribution missing. Run scripts/fetch-cef.ps1 first.")
endif()
list(APPEND CMAKE_MODULE_PATH "${CEF_ROOT}/cmake")
find_package(CEF REQUIRED)

if(NOT OS_WINDOWS OR NOT USE_SANDBOX)
  message(FATAL_ERROR "Meowlink requires the Windows CEF sandbox and bootstrap.")
endif()

add_subdirectory("${CEF_LIBCEF_DLL_WRAPPER_PATH}" libcef_dll_wrapper)
ADD_LOGICAL_TARGET(libcef_lib "${CEF_LIB_DEBUG}" "${CEF_LIB_RELEASE}")
SET_CEF_TARGET_OUT_DIR()

add_library(meowlink SHARED
  src/main.cpp
  src/browser/client.cpp
  src/browser/navigation.cpp
  src/browser/tabs.cpp
  src/ui/browser_window.cpp
)
SET_LIBRARY_TARGET_PROPERTIES(meowlink)
target_compile_features(meowlink PRIVATE cxx_std_20)
target_include_directories(meowlink PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(meowlink PRIVATE libcef_lib libcef_dll_wrapper ${CEF_STANDARD_LIBS})

COPY_SINGLE_FILE(meowlink "${CEF_BINARY_DIR}/bootstrap.exe" "${CEF_TARGET_OUT_DIR}/meowlink.exe")
COPY_FILES(meowlink "${CEF_BINARY_FILES}" "${CEF_BINARY_DIR}" "${CEF_TARGET_OUT_DIR}")
COPY_FILES(meowlink "${CEF_RESOURCE_FILES}" "${CEF_RESOURCE_DIR}" "${CEF_TARGET_OUT_DIR}")
COPY_SINGLE_FILE(meowlink "${CEF_ROOT}/LICENSE.txt" "${CEF_TARGET_OUT_DIR}/CEF-LICENSE.txt")
COPY_SINGLE_FILE(meowlink "${CEF_ROOT}/CREDITS.html" "${CEF_TARGET_OUT_DIR}/CEF-CREDITS.html")
SET_LPAC_ACLS(meowlink)
set_target_properties(meowlink PROPERTIES VS_DEBUGGER_COMMAND "$<TARGET_FILE_DIR:meowlink>/meowlink.exe")
