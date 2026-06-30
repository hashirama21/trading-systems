file(GLOB SOURCES "*/*.cpp")

add_library(libtrading STATIC ${SOURCES})
target_link_libraries(libtrading PUBLIC libexchange)
target_include_directories(libtrading PUBLIC ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/trading)
