# CMakeLists.txt (v1.4 - Thêm icon cho file exe)

cmake_minimum_required(VERSION 3.16)
# Bật trình biên dịch tài nguyên (RC) của Windows
project(QCVideo VERSION 1.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)
find_package(OpenCV REQUIRED COMPONENTS core imgproc videoio)

set(FFMPEG_DIR ${CMAKE_SOURCE_DIR}/ffmpeg)
include_directories(${FFMPEG_DIR}/include)
link_directories(${FFMPEG_DIR}/lib)

set(FFMPEG_LIBS
    avformat
    avcodec
    swscale
    avutil
)

qt_add_resources(RESOURCES src/resources.qrc)

# Thêm các file mã nguồn vào project
# Thêm file icon.rc và version.h để đặt icon cho file .exe
add_executable(QCVideo_v1.0 WIN32
    src/main.cpp
    src/types.h
    src/mainwindow.h
    src/mainwindow.cpp
    src/videowidget.h
    src/videowidget.cpp
    src/videoprocessor.h
    src/videoprocessor.cpp
    src/ffmpeg_updater.h
    src/ffmpeg_updater.cpp
    src/version.h
    src/icon.rc
    ${RESOURCES}
)

target_link_libraries(QCVideo_v1.0 PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    ${OpenCV_LIBS}
    ${FFMPEG_LIBS}
)
