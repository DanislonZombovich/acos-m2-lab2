cmake_minimum_required(VERSION 3.16)
project(acos_m2_lab2 VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_library(lab2_core STATIC
    src/core/pipeline.cpp
)
target_include_directories(lab2_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(lab2_core PUBLIC Threads::Threads)

if(MSVC)
    set(LAB2_WARNINGS /W4 /utf-8)
else()
    set(LAB2_WARNINGS -Wall -Wextra -Wpedantic)
endif()

target_compile_options(lab2_core PRIVATE ${LAB2_WARNINGS})

enable_testing()

add_executable(test_pipeline tests/test_pipeline.cpp)
target_link_libraries(test_pipeline PRIVATE lab2_core)
target_compile_options(test_pipeline PRIVATE ${LAB2_WARNINGS})
add_test(NAME pipeline_tests COMMAND test_pipeline)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/domain/utf8_utils.cpp" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/domain/contact.cpp" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/domain/contact_index.cpp" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/domain/contact_task.cpp")
    add_library(lab2_domain STATIC
        src/domain/utf8_utils.cpp
        src/domain/contact.cpp
        src/domain/contact_index.cpp
        src/domain/contact_task.cpp
    )
    target_include_directories(lab2_domain PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(lab2_domain PUBLIC lab2_core)
    target_compile_options(lab2_domain PRIVATE ${LAB2_WARNINGS})

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_contacts.cpp")
        add_executable(test_contacts tests/test_contacts.cpp)
        target_link_libraries(test_contacts PRIVATE lab2_domain)
        target_compile_options(test_contacts PRIVATE ${LAB2_WARNINGS})
        add_test(NAME contacts_tests COMMAND test_contacts)
    endif()
endif()

if(TARGET lab2_domain AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/io/stream_io.cpp")
    add_library(lab2_io STATIC
        src/io/stream_io.cpp
    )
    target_include_directories(lab2_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(lab2_io PUBLIC lab2_domain)
    target_compile_options(lab2_io PRIVATE ${LAB2_WARNINGS})

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
        add_executable(contacts_pipeline src/main.cpp)
        target_link_libraries(contacts_pipeline PRIVATE lab2_io)
        if(WIN32)
            target_link_libraries(contacts_pipeline PRIVATE shell32)
        endif()
        target_compile_options(contacts_pipeline PRIVATE ${LAB2_WARNINGS})
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_integration.cpp")
        add_executable(test_integration tests/test_integration.cpp)
        target_link_libraries(test_integration PRIVATE lab2_io)
        target_compile_options(test_integration PRIVATE ${LAB2_WARNINGS})
        add_test(NAME integration_tests COMMAND test_integration)
    endif()
endif()
