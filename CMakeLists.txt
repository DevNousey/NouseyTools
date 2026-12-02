cmake_minimum_required(VERSION 3.20)
project(NouseyTools LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(IMGUI ${CMAKE_SOURCE_DIR}/external/imgui)
add_executable(NouseyTools WIN32
  src/main.cpp src/utils/util.cpp src/core/app.cpp src/downloader/downloader.cpp src/converter/converter.cpp
  src/ui/pages.cpp src/ui/widgets.cpp
  ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp ${IMGUI}/imgui_widgets.cpp
  ${IMGUI}/misc/cpp/imgui_stdlib.cpp ${IMGUI}/backends/imgui_impl_win32.cpp ${IMGUI}/backends/imgui_impl_dx11.cpp
  assets/app.rc)
target_include_directories(NouseyTools PRIVATE ${IMGUI} ${IMGUI}/backends ${CMAKE_SOURCE_DIR}/external/json/include)
target_compile_definitions(NouseyTools PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(NouseyTools PRIVATE d3d11 d3dcompiler dxgi dwmapi shell32 ole32 uuid user32 gdi32)
if(MSVC)
  target_compile_options(NouseyTools PRIVATE /utf-8 /W3)
  target_link_options(NouseyTools PRIVATE /MANIFEST:NO)
else()
  target_link_options(NouseyTools PRIVATE -static -municode -s)
endif()
