cmake_minimum_required(VERSION 3.16)

project(QtUsbSerial VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick WebSockets Network Widgets)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(QtUsbSerial
    src/main.cpp
    src/serialmanager.h
    src/serialmanager.cpp
    src/networkmanager.h
    src/networkmanager.cpp
    src/sonarlink.h
    src/sonarlink.cpp
    src/waterfallitem.h
    src/waterfallitem.cpp
    src/selftestsource.h
    src/selftestsource.cpp
    src/pointclouditem.h
    src/pointclouditem.cpp
    src/ffmpegdecoder.h
    src/ffmpegdecoder.cpp
    src/playercontroller.h
    src/playercontroller.cpp
    src/videoitem.h
    src/videoitem.cpp
)

qt_add_qml_module(QtUsbSerial
    URI QtUsbSerial
    QML_FILES
        Main.qml
        qml/CommPage.qml
        qml/SonarPage.qml
        qml/StatusPage.qml
        qml/StreamPlayerView.qml
)

if(ANDROID)
    set(QT_MQTT_LIB ${CMAKE_CURRENT_SOURCE_DIR}/lib/libQt6Mqtt_arm64-v8a.so)
    target_link_libraries(QtUsbSerial PRIVATE ${QT_MQTT_LIB})
    set_target_properties(QtUsbSerial PROPERTIES QT_ANDROID_EXTRA_LIBS ${QT_MQTT_LIB})
endif()

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
set_target_properties(QtUsbSerial PROPERTIES
#    MACOSX_BUNDLE_GUI_IDENTIFIER com.example.QtUsbSerial
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(QtUsbSerial
    PRIVATE Qt6::Quick
    Qt6::WebSockets
    Qt6::Network
    Qt6::Widgets
)

# ★ 新增 FFmpeg
set(FFMPEG_DIR ${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/ffmpeg)
set(FFMPEG_LIB ${CMAKE_CURRENT_SOURCE_DIR}/android/libs/${ANDROID_ABI})
target_include_directories(QtUsbSerial PRIVATE ${FFMPEG_DIR}/include)

if(ANDROID)
    target_link_libraries(QtUsbSerial PRIVATE
        ${FFMPEG_LIB}/libavformat.so
        ${FFMPEG_LIB}/libavcodec.so
        ${FFMPEG_LIB}/libavutil.so
        ${FFMPEG_LIB}/libswscale.so
        ${FFMPEG_LIB}/libswresample.so
    )
endif()

target_include_directories(QtUsbSerial PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include)

set_target_properties(QtUsbSerial PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/android
)

include(GNUInstallDirs)
install(TARGETS QtUsbSerial
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
