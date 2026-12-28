cmake_minimum_required(VERSION 3.20)
project(electrochem_data_studio VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# 核心库：解析、识别、计算、口径、方法学文本、报告生成（纯 C++17，无第三方依赖）
add_library(eds_core STATIC
  src/core/version.cpp
  src/core/text.cpp
  src/core/units.cpp
  src/core/parser.cpp
  src/core/detect.cpp
  src/core/analyze.cpp
  src/core/method.cpp
  src/core/json.cpp
  src/core/jsonread.cpp
  src/core/report.cpp
  src/core/zip.cpp
  src/core/api.cpp
)
target_include_directories(eds_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# 命令行入口
add_executable(eds src/cli/main.cpp src/server/server.cpp)
target_link_libraries(eds PRIVATE eds_core)
if(WIN32)
  target_link_libraries(eds PRIVATE ws2_32)
  if(MINGW)
    # 发布版 exe 自包含：不依赖 MSYS2 的 libstdc++-6.dll / libgcc_s_seh-1.dll
    target_link_options(eds PRIVATE -static)
  endif()
endif()

# 单元测试
enable_testing()
add_executable(eds_tests tests/test_main.cpp)
target_link_libraries(eds_tests PRIVATE eds_core)
if(WIN32)
  target_link_libraries(eds_tests PRIVATE ws2_32)
  if(MINGW)
    target_link_options(eds_tests PRIVATE -static)
  endif()
endif()
add_test(NAME eds_tests COMMAND eds_tests)
