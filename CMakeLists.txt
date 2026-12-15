cmake_minimum_required(VERSION 3.21)
project(RFCoordination VERSION 0.1.0 LANGUAGES CXX)
include(GNUInstallDirs)

if(NOT RF_PACKAGE_VERSION)
    set(RF_PACKAGE_VERSION ${PROJECT_VERSION})
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
find_package(yaml-cpp REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(SoapySDR REQUIRED)

add_executable(rf-coordination
    src/main.cpp
    src/MainWindow.cpp
    src/BandPlanWidget.cpp
    src/RfCatalog.cpp
    src/ShowProject.cpp
    src/ConflictChecker.cpp
    src/SdrMonitorWindow.cpp
    src/RfSweepWorker.cpp
)

add_custom_target(rf-data ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data/catalog" "${CMAKE_CURRENT_BINARY_DIR}/data/catalog"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data/regions" "${CMAKE_CURRENT_BINARY_DIR}/data/regions"
    COMMENT "Copying RF catalog and regional data"
    VERBATIM
)
add_dependencies(rf-coordination rf-data)

target_include_directories(rf-coordination PRIVATE src)
target_link_libraries(rf-coordination PRIVATE Qt6::Widgets yaml-cpp SQLite::SQLite3 SoapySDR)
target_compile_definitions(rf-coordination PRIVATE RF_APP_VERSION="${RF_PACKAGE_VERSION}")

install(TARGETS rf-coordination
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    BUNDLE DESTINATION .
)
install(DIRECTORY data/catalog DESTINATION ${CMAKE_INSTALL_DATADIR}/rf-coordination)
install(DIRECTORY data/regions DESTINATION ${CMAKE_INSTALL_DATADIR}/rf-coordination)

# CPack packages the same install tree used by `cmake --install`. Debian and
# RPM packages derive their runtime library dependencies from the linked binary.
set(CPACK_PACKAGE_NAME "rf-coordination")
set(CPACK_PACKAGE_VENDOR "RF Coordination")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Wireless RF coordination desktop application")
set(CPACK_PACKAGE_VERSION ${RF_PACKAGE_VERSION})
set(CPACK_PACKAGE_CONTACT "RF Coordination maintainers")
if(NOT RF_PACKAGE_FLAVOR)
    set(RF_PACKAGE_FLAVOR ${CMAKE_SYSTEM_NAME})
endif()
set(CPACK_PACKAGE_FILE_NAME "rf-coordination-${RF_PACKAGE_VERSION}-${RF_PACKAGE_FLAVOR}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_GENERATOR "TGZ;ZIP;DEB;RPM")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "RF Coordination maintainers")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_RPM_PACKAGE_AUTOREQ ON)
include(CPack)
