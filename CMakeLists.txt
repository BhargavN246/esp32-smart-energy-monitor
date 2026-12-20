cmake_minimum_required(VERSION 3.16)
project(esp32_smart_energy_monitor_core LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(energy_core STATIC
    src/core/energy_meter.cpp
    src/core/power_manager.cpp
    src/core/mqtt_payload.cpp
    src/core/ota_security.cpp
)

target_include_directories(energy_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(energy_core PUBLIC HOST_TEST=1)

if(MSVC)
    target_compile_options(energy_core PRIVATE /W4 /WX-)
else()
    target_compile_options(energy_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(test_energy_meter tests/test_energy_meter.cpp)
    target_link_libraries(test_energy_meter PRIVATE energy_core)
    add_test(NAME test_energy_meter COMMAND test_energy_meter)

    add_executable(test_power_manager tests/test_power_manager.cpp)
    target_link_libraries(test_power_manager PRIVATE energy_core)
    add_test(NAME test_power_manager COMMAND test_power_manager)

    add_executable(test_ota_security tests/test_ota_security.cpp)
    target_link_libraries(test_ota_security PRIVATE energy_core)
    add_test(NAME test_ota_security COMMAND test_ota_security)
endif()
