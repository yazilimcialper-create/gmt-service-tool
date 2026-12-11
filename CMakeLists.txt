cmake_minimum_required(VERSION 3.16)
project(GmtServiceTool VERSION 0.3.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Kaynaklar UTF-8 (Türkçe metinler); MSVC varsayılan olarak yerel kod sayfasıyla okur
if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets SerialBus)
message(STATUS "Qt sürümü: ${QT_VERSION}")

# Derleme bilgisi (Hakkında penceresi): sürümler configure sırasında,
# derleme zamanı her derlemede otomatik üretilir.
if(CMAKE_CONFIGURATION_TYPES)
    set(GMT_BUILD_TYPE "çoklu yapılandırma")
elseif(CMAKE_BUILD_TYPE)
    set(GMT_BUILD_TYPE "${CMAKE_BUILD_TYPE}")
else()
    set(GMT_BUILD_TYPE "belirtilmedi")
endif()
set(GMT_GEN_DIR "${CMAKE_BINARY_DIR}/generated")
configure_file(cmake/BuildInfo.h.in "${GMT_GEN_DIR}/BuildInfo.h" @ONLY)
add_custom_target(gmt_build_stamp
    COMMAND ${CMAKE_COMMAND} -DOUT=${GMT_GEN_DIR}/BuildStamp.h -P ${CMAKE_SOURCE_DIR}/cmake/BuildStamp.cmake
    BYPRODUCTS ${GMT_GEN_DIR}/BuildStamp.h
    COMMENT "Derleme zamanı damgası")

add_library(gmt_core STATIC
    src/ccp/CcpDefs.h src/ccp/CcpDefs.cpp
    src/ccp/Measurement.h src/ccp/Measurement.cpp
    src/ccp/CcpMaster.h src/ccp/CcpMaster.cpp
    src/common/CanBus.h src/common/CanBus.cpp
    src/ecu/EcuMemoryMap.h
    src/ecu/DummyEcu.h src/ecu/DummyEcu.cpp
    src/ecu/SoftwareImage.h src/ecu/SoftwareImage.cpp
)
target_include_directories(gmt_core PUBLIC src)
target_link_libraries(gmt_core PUBLIC Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::SerialBus)

add_executable(gmt WIN32
    apps/gmt/main.cpp
    apps/gmt/MainWindow.h apps/gmt/MainWindow.cpp
    apps/gmt/TrendWidget.h apps/gmt/TrendWidget.cpp
    apps/gmt/AppContext.h apps/gmt/AppContext.cpp
    apps/gmt/HistoryLog.h apps/gmt/HistoryLog.cpp
    apps/gmt/ServicePages.h apps/gmt/ServicePages.cpp
    apps/gmt/SoftwareUpdateDialog.h apps/gmt/SoftwareUpdateDialog.cpp
    apps/gmt/AboutDialog.h apps/gmt/AboutDialog.cpp
)
target_link_libraries(gmt PRIVATE gmt_core Qt${QT_VERSION_MAJOR}::Widgets)
target_include_directories(gmt PRIVATE ${GMT_GEN_DIR})
add_dependencies(gmt gmt_build_stamp)
