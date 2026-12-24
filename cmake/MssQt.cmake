find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets OpenGLWidgets Svg Network)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(MSS_APP_SOURCES
    src/app/main.cpp
    src/app/Diagnostics.cpp
    src/app/MpvProbe.cpp
    src/app/MpvProbe.h
    src/app/RenderCheck.cpp
    src/app/RenderCheck.h
    src/app/Diagnostics.h
    src/app/Application.cpp
    src/app/Application.h
    src/app/ui/Theme.cpp
    src/app/ui/Theme.h
    src/app/ui/Icons.cpp
    src/app/ui/Icons.h
    src/app/ui/Widgets.cpp
    src/app/ui/Widgets.h
    src/app/ui/MainWindow.cpp
    src/app/ui/MainWindow.h
    src/app/ui/Pages.cpp
    src/app/ui/Pages.h
    src/app/ui/player/PlayerPage.cpp
    src/app/ui/player/PlayerPage.h
    src/app/ui/player/SeekBar.cpp
    src/app/ui/player/SeekBar.h
    src/app/ui/player/MpvVideoWidget.cpp
    src/app/ui/player/MpvVideoWidget.h
    src/app/ui/player/SubtitleOverlay.cpp
    src/app/ui/player/SubtitleOverlay.h
    src/app/net/DlnaClient.cpp
    src/app/net/DlnaClient.h
    src/app/net/RemoteServer.cpp
    src/app/net/RemoteServer.h
    src/app/platform/PlatformInfo.cpp
    src/app/platform/PlatformInfo.h
    src/app/platform/FileAssociationWriter.cpp
    src/app/platform/FileAssociationWriter.h
    resources/resources.qrc)

add_executable(mss-player ${MSS_APP_SOURCES})
target_link_libraries(mss-player PRIVATE
    mss_core
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::OpenGLWidgets Qt6::Svg Qt6::Network)
target_include_directories(mss-player PRIVATE src src/app include)
target_compile_definitions(mss-player PRIVATE
    MSS_APP_ID="com.mss.player")
set_target_properties(mss-player PROPERTIES WIN32_EXECUTABLE TRUE MACOSX_BUNDLE FALSE)
mss_set_warnings(mss-player)

if(WIN32)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/win/app.rc")
        target_sources(mss-player PRIVATE resources/win/app.rc)
    endif()
    target_sources(mss-player PRIVATE "${CMAKE_BINARY_DIR}/generated/mss-player.rc")
    find_program(MSS_WINDEPLOYQT windeployqt HINTS "${Qt6_DIR}/../../../bin")
    if(MSS_WINDEPLOYQT)
        add_custom_command(TARGET mss-player POST_BUILD
            COMMAND "${MSS_WINDEPLOYQT}" --no-translations --no-system-d3d-compiler --no-opengl-sw
                    "$<TARGET_FILE:mss-player>"
            COMMENT "Deploying the Qt runtime next to mss-player.exe")
    endif()
endif()
