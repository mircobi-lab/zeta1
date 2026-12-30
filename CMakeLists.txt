cmake_minimum_required(VERSION 3.22)
set(ZETA1_VERSION "0.1.0" CACHE STRING "Versione")
project(Zeta1 VERSION ${ZETA1_VERSION} LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(CoreTests Tests/CoreTests.cpp Source/Z1Core.cpp)
enable_testing()
add_test(NAME CoreTests COMMAND CoreTests)

add_executable(WriteMapping Tests/WriteMapping.cpp Source/Djay.cpp)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(TARGET WriteMapping POST_BUILD COMMAND WriteMapping > "${CMAKE_BINARY_DIR}/prova.djayMidiMapping")
add_test(NAME DjayMapping COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/Tests/check_mapping.py"
    "${CMAKE_BINARY_DIR}/prova.djayMidiMapping" "${CMAKE_SOURCE_DIR}/docs/keypaths-verificati.txt")

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.5 GIT_SHALLOW TRUE)
set(BUILD_SHARED_LIBS OFF)
set(HIDAPI_WITH_LIBUSB OFF)
set(HIDAPI_BUILD_HIDTEST OFF)
FetchContent_Declare(hidapi GIT_REPOSITORY https://github.com/libusb/hidapi.git GIT_TAG hidapi-0.15.0 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE hidapi)

if(APPLE)
    set(HIDAPI_MAC_DIR "${hidapi_SOURCE_DIR}/mac")     # hidapi_darwin.h
endif()

juce_add_gui_app(Zeta1
    PRODUCT_NAME "Zeta1" COMPANY_NAME "MBStudio91" BUNDLE_ID "fun.mbstudio91.zeta1" VERSION ${ZETA1_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
juce_add_binary_data(Zeta1Fonts NAMESPACE MBStudioUIFonts HEADER_NAME MBStudioUIFonts.h SOURCES
    MBStudioUI/fonts/BebasNeue-Regular.ttf MBStudioUI/fonts/Antonio-Thin.ttf MBStudioUI/fonts/Antonio-Light.ttf
    MBStudioUI/fonts/Antonio-Bold.ttf MBStudioUI/brand/mbstudio91-logo.png MBStudioUI/brand/mbstudio91-wordmark.png)
target_sources(Zeta1 PRIVATE Source/Main.cpp Source/Engine.cpp Source/Z1Core.cpp Source/Djay.cpp MBStudioUI/MBStudioLookAndFeel.cpp)
if(APPLE)
    target_sources(Zeta1 PRIVATE Source/Mac.mm)
    target_link_libraries(Zeta1 PRIVATE "-framework AppKit")
endif()
target_include_directories(Zeta1 PRIVATE MBStudioUI Source ${HIDAPI_MAC_DIR})
target_compile_definitions(Zeta1 PRIVATE ZETA1_VERSION="${ZETA1_VERSION}" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_JACK=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Zeta1 PRIVATE Zeta1Fonts hidapi::hidapi juce::juce_audio_devices juce::juce_gui_basics juce::juce_gui_extra
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# motore vero, libreria USB finta
juce_add_console_app(EngineTests PRODUCT_NAME "EngineTests")
target_sources(EngineTests PRIVATE Tests/EngineTests.cpp Source/Engine.cpp Source/Z1Core.cpp)
target_include_directories(EngineTests PRIVATE $<TARGET_PROPERTY:hidapi::hidapi,INTERFACE_INCLUDE_DIRECTORIES> ${HIDAPI_MAC_DIR})
target_compile_definitions(EngineTests PRIVATE ZETA1_VERSION="prova" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_JACK=0)
target_link_libraries(EngineTests PRIVATE juce::juce_audio_devices juce::juce_gui_basics juce::juce_recommended_config_flags)
add_test(NAME EngineTests COMMAND EngineTests)
