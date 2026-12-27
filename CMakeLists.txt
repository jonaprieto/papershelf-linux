cmake_minimum_required(VERSION 3.21)
project(papershelf VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(mupdf REQUIRED IMPORTED_TARGET mupdf)
pkg_check_modules(sqlite REQUIRED IMPORTED_TARGET sqlite3)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB papershelf_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM papershelf_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(papershelf_core STATIC ${papershelf_sources})
target_include_directories(papershelf_core PUBLIC src)
target_compile_definitions(papershelf_core PUBLIC PAPERSHELF_VERSION="${PROJECT_VERSION}")
target_link_libraries(papershelf_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus
  PkgConfig::mupdf PkgConfig::sqlite)
target_compile_options(papershelf_core PUBLIC -Wall -Wextra)

add_executable(papershelf src/main.cpp src/resources.qrc)
target_link_libraries(papershelf PRIVATE papershelf_core)

enable_testing()
file(GLOB papershelf_tests CONFIGURE_DEPENDS tests/*_tests.cpp)
foreach(source ${papershelf_tests})
  get_filename_component(name ${source} NAME_WE)
  # The window tests load the real Main.qml, so they carry the resources too.
  add_executable(${name} ${source} src/resources.qrc)
  target_link_libraries(${name} PRIVATE papershelf_core Qt6::Test)
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endforeach()

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS papershelf RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/papershelf.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# Omarchy's icon set puts a link here, drawn in the theme's colours; keep it.
install(CODE "set(icons \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps\")
if(NOT IS_SYMLINK \"\${icons}/papershelf.svg\")
  file(INSTALL \"${CMAKE_SOURCE_DIR}/share/papershelf.svg\" DESTINATION \"\${icons}\")
endif()")
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/papershelf)
