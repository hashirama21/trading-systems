file(GLOB SOURCES "*/*.cpp")

add_library(libexchange STATIC ${SOURCES})
target_link_libraries(libexchange PUBLIC libcommon)
target_include_directories(libexchange PUBLIC ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/exchange)
