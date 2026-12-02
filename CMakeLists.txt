cmake_minimum_required(VERSION 3.21)

project(kode-images VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Qml Quick Svg Test)
qt_standard_project_setup(REQUIRES 6.12)

# Kode's SDK: KodeSdk_DIR its release's lib/cmake/KodeSdk (tools/fetch-sdk.sh),
# or a Kode build's sdk/.
find_package(KodeSdk 1.3 REQUIRED)

# What the tests reach without Kode.
add_library(images_core STATIC src/ImageOps.h src/ImageOps.cpp src/ImageTools.h src/ImageTools.cpp src/SvgSource.h src/SvgSource.cpp src/IconFile.h src/IconFile.cpp)
target_include_directories(images_core PUBLIC src)
target_link_libraries(images_core PUBLIC Qt6::Gui Qt6::Svg)
set_target_properties(images_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Laid out in build/plugin as Kode loads it (kode --plugin-folder build/plugin);
# package-plugin makes its zip.
kode_add_plugin(kodeplugin_images
    MANIFEST kode-plugin.json
    QML_FILES qml/Viewer.qml qml/CropOverlay.qml qml/AdjustPanel.qml qml/SvgViewer.qml qml/SvgInspector.qml qml/MarkupLayer.qml qml/ExportSheet.qml qml/CanvasSheet.qml qml/ResizeSheet.qml qml/IconViewer.qml qml/IconInspector.qml
    SOURCES src/ImageEditor.h src/ImageEditor.cpp src/ImageCanvas.h src/ImageCanvas.cpp src/SvgPreview.h src/SvgPreview.cpp src/IconEditor.h src/IconEditor.cpp
    RESOURCES qml/checker.svg
)
target_link_libraries(kodeplugin_images PRIVATE images_core Qt6::Quick Qt6::Svg)

foreach(target images_core kodeplugin_images)
    target_compile_options(${target} PRIVATE -fno-exceptions -Wall -Wextra)
endforeach()

enable_testing()
add_subdirectory(tests)
