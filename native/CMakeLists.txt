cmake_minimum_required(VERSION 3.20)
project(raybridge_native LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(RB_WITH_NGX "Sertakan NVIDIA DLSS lewat NGX SDK resmi" ON)
option(RB_BUILD_TESTS "Bangun tes native (Linux + X11)" OFF)
set(NGX_SDK_DIR "" CACHE PATH "Folder hasil clone github.com/NVIDIA/DLSS")

# CRT statis: sebagian JDK membawa msvcp140.dll lama yang bentrok dengan DLL ber-CRT dinamis.
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
endif()

include(FetchContent)
FetchContent_Declare(vulkan_headers GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
                     GIT_TAG v1.4.318 GIT_SHALLOW TRUE SOURCE_SUBDIR none)
FetchContent_Declare(volk GIT_REPOSITORY https://github.com/zeux/volk.git
                     GIT_TAG 1.4.304 GIT_SHALLOW TRUE SOURCE_SUBDIR none)
FetchContent_Declare(vma GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
                     GIT_TAG v3.2.1 GIT_SHALLOW TRUE SOURCE_SUBDIR none)
FetchContent_MakeAvailable(vulkan_headers volk vma)

if(NOT DEFINED ENV{JAVA_HOME} AND NOT JAVA_HOME)
  message(FATAL_ERROR "Set JAVA_HOME ke JDK 17 (dibutuhkan untuk jni.h)")
endif()
if(NOT JAVA_HOME)
  file(TO_CMAKE_PATH "$ENV{JAVA_HOME}" JAVA_HOME)
endif()

add_library(raybridge_core STATIC
  src/common.cpp src/gl_api.cpp src/gl_passes.cpp src/vk_context.cpp src/vma_impl.cpp
  src/interop.cpp src/dlss.cpp src/rt_scene.cpp src/renderer.cpp ${volk_SOURCE_DIR}/volk.c)
target_include_directories(raybridge_core PUBLIC src ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(raybridge_core SYSTEM PUBLIC
  ${vulkan_headers_SOURCE_DIR}/include ${volk_SOURCE_DIR} ${vma_SOURCE_DIR}/include)
target_compile_definitions(raybridge_core PUBLIC VK_NO_PROTOTYPES)
if(WIN32)
  target_compile_definitions(raybridge_core PUBLIC VK_USE_PLATFORM_WIN32_KHR UNICODE _UNICODE
    NOMINMAX WIN32_LEAN_AND_MEAN)  # tanpa ini windows.h menimpa std::min dan std::max
  target_link_libraries(raybridge_core PUBLIC advapi32 user32)
else()
  target_link_libraries(raybridge_core PUBLIC ${CMAKE_DL_LIBS})
endif()
if(MSVC)
  target_compile_options(raybridge_core PUBLIC /utf-8 /EHsc PRIVATE /W3)
  target_compile_definitions(raybridge_core PUBLIC _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(raybridge_core PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wno-missing-field-initializers>)
endif()

if(RB_WITH_NGX)
  if(NOT EXISTS "${NGX_SDK_DIR}/include/nvsdk_ngx_vk.h")
    message(FATAL_ERROR "NGX_SDK_DIR tidak berisi DLSS SDK. Jalankan scripts/get-dlss-sdk.ps1 atau pakai -DRB_WITH_NGX=OFF")
  endif()
  target_include_directories(raybridge_core SYSTEM PRIVATE "${NGX_SDK_DIR}/include")
  target_compile_definitions(raybridge_core PRIVATE RB_WITH_NGX=1)
  if(WIN32)
    if(NOT MSVC)
      message(FATAL_ERROR "DLSS SDK untuk Windows harus ditautkan dengan MSVC")
    endif()
    # Varian "_s" memakai CRT statis rilis (/MT), sama dengan CMAKE_MSVC_RUNTIME_LIBRARY di atas.
    target_link_libraries(raybridge_core PUBLIC ${NGX_SDK_DIR}/lib/Windows_x86_64/x64/nvsdk_ngx_s.lib)
  else()
    target_link_libraries(raybridge_core PUBLIC ${NGX_SDK_DIR}/lib/Linux_x86_64/libnvsdk_ngx.a ${CMAKE_DL_LIBS})
  endif()
else()
  target_compile_definitions(raybridge_core PRIVATE RB_WITH_NGX=0)
endif()

add_library(raybridge_native SHARED src/jni_bridge.cpp)
target_include_directories(raybridge_native SYSTEM PRIVATE "${JAVA_HOME}/include"
  "${JAVA_HOME}/include/$<IF:$<BOOL:${WIN32}>,win32,linux>")
target_link_libraries(raybridge_native PRIVATE raybridge_core)
set_target_properties(raybridge_native PROPERTIES PREFIX "" OUTPUT_NAME raybridge_native
  CXX_VISIBILITY_PRESET hidden)
if(NOT WIN32)
  target_link_options(raybridge_native PRIVATE -Wl,--exclude-libs,ALL)
endif()
install(TARGETS raybridge_native RUNTIME DESTINATION . LIBRARY DESTINATION .)

if(RB_BUILD_TESTS)
  add_executable(raybridge_tests tests/native_tests.cpp)
  target_link_libraries(raybridge_tests PRIVATE raybridge_core X11 GL)
endif()
