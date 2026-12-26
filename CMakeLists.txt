cmake_minimum_required(VERSION 3.20)

project(DREAM VERSION 1.3.0 DESCRIPTION "Dynamic evacuation routing and optimization network" LANGUAGES CXX)

include(CTest)
include(GNUInstallDirs)

option(DREAM_BUILD_BENCHMARKS "Build the optional synthetic-grid performance benchmark" OFF)

add_library(dream_core src/evacuation.cpp src/geojson.cpp)
target_include_directories(dream_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(dream_core PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(dream_core PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(dream_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
endif()

add_executable(dream main.cpp)
target_link_libraries(dream PRIVATE dream_core)
if(MSVC)
    target_compile_options(dream PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(dream PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
endif()
target_compile_definitions(dream PRIVATE DREAM_VERSION="${PROJECT_VERSION}")

if(BUILD_TESTING)
    add_executable(dream_tests tests/test_evacuation.cpp)
    target_link_libraries(dream_tests PRIVATE dream_core)
    if(MSVC)
        target_compile_options(dream_tests PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(dream_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
    endif()
    add_test(NAME dream_unit_tests COMMAND dream_tests)

    add_executable(dream_geojson_tests tests/test_geojson.cpp)
    target_link_libraries(dream_geojson_tests PRIVATE dream_core)
    if(MSVC)
        target_compile_options(dream_geojson_tests PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(dream_geojson_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
    endif()
    add_test(NAME dream_geojson_unit_tests COMMAND dream_geojson_tests)

    find_package(Python3 3.9 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(
            NAME dream_cli_json_tests
            COMMAND "${Python3_EXECUTABLE}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_json_smoke.py"
                    "$<TARGET_FILE:dream>"
        )
        add_test(
            NAME dream_geojson_cli_tests
            COMMAND "${Python3_EXECUTABLE}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/geojson_cli_smoke.py"
                    "$<TARGET_FILE:dream>"
        )
    endif()
endif()

install(TARGETS dream
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES examples/demo.dream examples/demo.geojson
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dream/examples
)
install(FILES
    README.md
    CHANGELOG.md
    docs/SCENARIO_FORMAT.md
    docs/GEOJSON_FORMAT.md
    docs/JSON_OUTPUT.md
    docs/dream-output.schema.json
    docs/DEPLOYMENT.md
    DESTINATION ${CMAKE_INSTALL_DOCDIR}
)

set(CPACK_PACKAGE_NAME "DREAM")
set(CPACK_PACKAGE_VENDOR "ATULPANDEYIITR")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Capacity-aware evacuation routing and optimization tool")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_FILE_NAME "DREAM-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_GENERATOR "ZIP;TGZ")
include(CPack)

if(DREAM_BUILD_BENCHMARKS)
    add_executable(dream_benchmark benchmarks/benchmark_planner.cpp)
    target_link_libraries(dream_benchmark PRIVATE dream_core)
    if(MSVC)
        target_compile_options(dream_benchmark PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(dream_benchmark PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
    endif()
endif()
