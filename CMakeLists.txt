cmake_minimum_required(VERSION 3.20)

project(hello-service C)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Configure with -A x64 - this service targets x64 only.")
endif()

add_executable(hello-service src/hello_service.c)
target_link_libraries(hello-service PRIVATE advapi32)
