cmake_minimum_required(VERSION 3.20)
set(CMAKE_CXX_STANDARD 20)

file(GLOB SOURCES "*.cpp")
add_library(libcommon STATIC ${SOURCES})
target_link_libraries(libcommon PUBLIC quill::quill pthread)
target_include_directories(libcommon PUBLIC ${PROJECT_SOURCE_DIR})
