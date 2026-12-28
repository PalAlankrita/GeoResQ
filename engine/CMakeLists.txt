cmake_minimum_required(VERSION 3.16)
project(GeoResQEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(GEORESQ_CORE_SOURCES
    src/spatial_rtree.cpp
    src/dependency_graph.cpp
    src/cascade_engine.cpp
    src/anomaly_guardrail.cpp
)

add_library(georesq_core STATIC ${GEORESQ_CORE_SOURCES})
target_include_directories(georesq_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)
target_compile_options(georesq_core PRIVATE -Wall -Wextra -Werror)

if(EMSCRIPTEN)
    add_executable(georesq_engine src/wasm_bindings.cpp)
    target_link_libraries(georesq_engine PRIVATE georesq_core)
    target_compile_options(georesq_engine PRIVATE -O3 -Wall -Wextra -Werror)

    option(GEORESQ_SINGLE_FILE "Emit single self-contained JS with embedded base64 WASM" OFF)

    set(GEORESQ_LINK_FLAGS
        "-O3 --bind -s MODULARIZE=1 -s ALLOW_MEMORY_GROWTH=1 -s EXPORTED_RUNTIME_METHODS=['HEAPF64','HEAPU8']"
    )
    if(GEORESQ_SINGLE_FILE)
        set(GEORESQ_LINK_FLAGS "${GEORESQ_LINK_FLAGS} -s SINGLE_FILE=1 -s EXPORT_NAME=GeoResQModule -s ENVIRONMENT=web,node")
    else()
        set(GEORESQ_LINK_FLAGS "${GEORESQ_LINK_FLAGS} -s EXPORT_ES6=1 -s ENVIRONMENT=web,worker,node")
    endif()

    set_target_properties(georesq_engine PROPERTIES
        LINK_FLAGS "${GEORESQ_LINK_FLAGS}"
        SUFFIX ".js"
    )
else()
    add_executable(prepare_geojson tools/prepare_geojson.cpp)
    target_include_directories(prepare_geojson PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
    target_compile_options(prepare_geojson PRIVATE -O2 -Wall -Wextra -Werror)

    add_executable(georesq_tests tests/engine_tests.cpp)
    target_link_libraries(georesq_tests PRIVATE georesq_core)
    target_compile_options(georesq_tests PRIVATE -O2 -Wall -Wextra -Werror)
endif()
