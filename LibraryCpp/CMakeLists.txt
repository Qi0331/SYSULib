cmake_minimum_required(VERSION 3.21)
project(CampusLibrary LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets Network Sql)
if(MSVC)
  add_compile_options(/utf-8)
endif()
add_executable(LibraryServer server.cpp database.cpp circulation.cpp insights.cpp)
target_link_libraries(LibraryServer PRIVATE Qt6::Network Qt6::Sql)
qt_add_resources(LibraryServer schema PREFIX "/" FILES schema.sql catalog.tsv)
add_executable(LibraryClient client.cpp)
target_link_libraries(LibraryClient PRIVATE Qt6::Widgets Qt6::Network)
# Qt Creator should run the reader GUI by default. The server is a background
# process and the admin GUI can still be launched from the build directory.
set_target_properties(LibraryClient PROPERTIES FOLDER "qtc_runnable")

add_executable(LibraryAdmin admin.cpp)
target_link_libraries(LibraryAdmin PRIVATE Qt6::Widgets Qt6::Network)


set(COVER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../LibraryWeb/assets/covers")
file(GLOB BOOK_COVERS CONFIGURE_DEPENDS "${COVER_DIR}/*.jpg")
qt_add_resources(LibraryClient jackets PREFIX "/jackets" BASE "${COVER_DIR}"
                 FILES ${BOOK_COVERS} "${COVER_DIR}/sources.json")
file(GLOB CAMPUS_IMAGES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/campus/*.jpg" "${CMAKE_CURRENT_SOURCE_DIR}/assets/campus/*.png")
qt_add_resources(LibraryClient campus PREFIX "/campus" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/campus" FILES ${CAMPUS_IMAGES})
qt_add_resources(LibraryAdmin campus_admin PREFIX "/campus" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/campus" FILES ${CAMPUS_IMAGES})
qt_add_resources(LibraryServer mobile_ui PREFIX "/mobile" BASE "${CMAKE_CURRENT_SOURCE_DIR}/mobile"
                 FILES "${CMAKE_CURRENT_SOURCE_DIR}/mobile/index.html"
                       "${CMAKE_CURRENT_SOURCE_DIR}/mobile/app.js"
                       "${CMAKE_CURRENT_SOURCE_DIR}/mobile/style.css")
qt_add_resources(LibraryServer campus_srv PREFIX "/campus" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/campus" FILES ${CAMPUS_IMAGES})
qt_add_resources(LibraryServer jackets_srv PREFIX "/jackets" BASE "${COVER_DIR}" FILES ${BOOK_COVERS})
