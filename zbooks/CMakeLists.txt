cmake_minimum_required(VERSION 3.21)
project(ZBooks VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

# SQLCipher: Linux/macOS via pkg-config (libsqlcipher-dev / brew install sqlcipher),
# Windows via vcpkg (vcpkg install sqlcipher).
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(SQLCIPHER IMPORTED_TARGET sqlcipher)
endif()
if(TARGET PkgConfig::SQLCIPHER)
  set(ZB_SQLCIPHER PkgConfig::SQLCIPHER)
else()
  find_package(sqlcipher CONFIG QUIET)
  if(TARGET sqlcipher::sqlcipher)
    set(ZB_SQLCIPHER sqlcipher::sqlcipher)
  else()
    find_package(unofficial-sqlcipher CONFIG REQUIRED)
    set(ZB_SQLCIPHER unofficial::sqlcipher::sqlcipher)
  endif()
endif()

# ---- core + storage (no UI) ----
file(GLOB_RECURSE LIB_SOURCES CONFIGURE_DEPENDS src/core/*.cpp src/core/*.h src/storage/*.cpp src/storage/*.h)
add_library(zbooks_lib STATIC ${LIB_SOURCES})
target_include_directories(zbooks_lib PUBLIC src)
target_link_libraries(zbooks_lib PUBLIC Qt6::Core ${ZB_SQLCIPHER})
set_target_properties(zbooks_lib PROPERTIES LINKER_LANGUAGE CXX)

# ---- app ----
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp src/ui/*.h src/main.cpp)
list(APPEND APP_SOURCES zbooks.qrc)
if(WIN32)
  list(APPEND APP_SOURCES resources/zbooks.rc)
endif()
add_executable(zbooks WIN32 ${APP_SOURCES})
target_link_libraries(zbooks PRIVATE zbooks_lib Qt6::Widgets Qt6::Network)
if(MSVC)
  target_compile_options(zbooks PRIVATE /utf-8)
  target_compile_options(zbooks_lib PRIVATE /utf-8)
endif()

# ---- tests ----  (run: ctest --test-dir build --output-on-failure)
enable_testing()
add_executable(storage_test tests/storage_test.cpp)
target_link_libraries(storage_test PRIVATE zbooks_lib)
add_test(NAME storage_test COMMAND storage_test)
