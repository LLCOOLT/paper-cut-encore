# Every folder in src is a module: a library pcc_NAME of its sources, and one test program for each .cpp in tests/NAME.
# Nothing here names a module, so a new one needs no change to this file. README.md says how to add one.
cmake_minimum_required(VERSION 3.25)
project(paper_cut_core LANGUAGES C CXX)

option(PCC_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})

find_package(Threads REQUIRED)

# What every library and test of ours is built with
add_library(pcc_options INTERFACE)
target_compile_features(pcc_options INTERFACE cxx_std_17)
target_compile_options(pcc_options INTERFACE -Wall -Wextra)

file(GLOB folders LIST_DIRECTORIES true RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/src CONFIGURE_DEPENDS src/*)
set(modules)
foreach(name IN LISTS folders)
    file(GLOB sources CONFIGURE_DEPENDS src/${name}/*.c src/${name}/*.cpp)
    if(sources)
        list(APPEND modules ${name})
        add_library(pcc_${name} STATIC ${sources})
        target_include_directories(pcc_${name} PUBLIC include)
        target_compile_features(pcc_${name} PUBLIC cxx_std_17)
        target_link_libraries(pcc_${name} PRIVATE $<BUILD_INTERFACE:pcc_options>)
        if(NOT name STREQUAL "base")
            target_link_libraries(pcc_${name} PUBLIC pcc_base)
        endif()
    endif()
endforeach()

# What a module needs besides: system libraries, other modules, code that isn't ours
foreach(name IN LISTS modules)
    include(src/${name}/module.cmake OPTIONAL)
endforeach()

if(PCC_TESTS)
    enable_testing()
    foreach(name IN LISTS modules)
        file(GLOB tests CONFIGURE_DEPENDS tests/${name}/*.cpp)
        foreach(source IN LISTS tests)
            get_filename_component(test ${source} NAME_WE)
            set(test ${name}_${test})
            add_executable(${test} ${source})
            target_include_directories(${test} PRIVATE tests)
            target_link_libraries(${test} PRIVATE pcc_${name} pcc_options)
            if(MINGW)
                target_link_options(${test} PRIVATE -static)  # runs without the compiler's folder in PATH
            endif()
            # (a folder of its own: test programs run at the same time)
            set(folder ${CMAKE_CURRENT_BINARY_DIR}/tests/${test})
            file(MAKE_DIRECTORY ${folder})
            add_test(NAME ${test} COMMAND ${test} WORKING_DIRECTORY ${folder})
            set_tests_properties(${test} PROPERTIES TIMEOUT 120)
        endforeach()
    endforeach()
endif()
