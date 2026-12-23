cmake_minimum_required(VERSION 3.22)
project(SolarSystemGazer VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ===== プラットフォーム判定 =====
if(ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick QuickControls2 Qml)
    qt_standard_project_setup(REQUIRES 6.5)
else()
    find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
endif()

# ===== アイコン生成ツール（デスクトップ/Android のみ。wasm ではホスト実行できない） =====
if(NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(icon_gen tools/icon_gen.cpp icon_draw.h)
    target_link_libraries(icon_gen PRIVATE Qt6::Core Qt6::Gui)

    # Android ランチャーアイコン (mipmap PNG) 生成ツール（手動実行）
    add_executable(android_icon_gen EXCLUDE_FROM_ALL tools/android_icon_gen.cpp icon_draw.h)
    target_link_libraries(android_icon_gen PRIVATE Qt6::Core Qt6::Gui)

    if(MSVC)
        target_compile_definitions(icon_gen PRIVATE _USE_MATH_DEFINES)
        target_compile_definitions(android_icon_gen PRIVATE _USE_MATH_DEFINES)
    endif()

    set(ICON_ICO "${CMAKE_CURRENT_BINARY_DIR}/app_icon.ico")

    if(WIN32)
        add_custom_command(
            OUTPUT  "${ICON_ICO}"
            COMMAND ${CMAKE_COMMAND} -E env "PATH=$<TARGET_FILE_DIR:Qt6::Core>;$ENV{PATH}"
                    $<TARGET_FILE:icon_gen> "${ICON_ICO}"
            DEPENDS icon_gen
            COMMENT "Generating app_icon.ico"
        )

        set(RC_FILE "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
        file(GENERATE OUTPUT "${RC_FILE}"
            CONTENT "IDI_ICON1 ICON \"${ICON_ICO}\"\n")
        set_source_files_properties("${RC_FILE}" PROPERTIES
            GENERATED TRUE
            OBJECT_DEPENDS "${ICON_ICO}"
        )
        set(APP_EXTRA_SOURCES "${RC_FILE}")
    else()
        add_custom_command(
            OUTPUT  ${ICON_ICO}
            COMMAND $<TARGET_FILE:icon_gen> ${ICON_ICO}
            DEPENDS icon_gen
            COMMENT "Generating app_icon.ico"
        )
        set(APP_EXTRA_SOURCES "")
    endif()

    add_custom_target(generate_icon DEPENDS ${ICON_ICO})
endif()

# ===== メインアプリ =====
if(ANDROID)
    # ----- Android (Qt Quick / QML) -----
    # バックエンド C++ のみ。QML_ELEMENT を持つファイルは qt_add_qml_module の SOURCES に記述する
    qt_add_executable(SolarSystemGazer
        main_android.cpp
        orbitalcalc.h
        orbitalcalc.cpp
        planetdata.h
        planetdata.cpp
        eventdetector.h
        eventdetector.cpp
    )

    qt_add_qml_module(SolarSystemGazer
        URI SolarSystemGazer
        VERSION 1.0
        QML_FILES
            qml/main.qml
            qml/EventListSheet.qml
        SOURCES
            solaritem.h   solaritem.cpp
            eventbridge.h eventbridge.cpp
    )

    target_link_libraries(SolarSystemGazer PRIVATE
        Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2
    )

    # Android SDK / バージョン設定（CI のタグ等から -D で上書き可能）
    set(SSG_ANDROID_COMPILE_SDK  "36"                 CACHE STRING "Android compileSdk version")
    set(SSG_ANDROID_BUILD_TOOLS  "36.0.0"             CACHE STRING "Android build-tools revision")
    set(SSG_ANDROID_VERSION_NAME "${PROJECT_VERSION}" CACHE STRING "Android versionName")
    set(SSG_ANDROID_VERSION_CODE "1"                  CACHE STRING "Android versionCode")

    set_target_properties(SolarSystemGazer PROPERTIES
        QT_ANDROID_PACKAGE_NAME              "net.nanamitm.solarsystemgazer"
        QT_ANDROID_APP_NAME                  "Solar System Gazer"
        QT_ANDROID_VERSION_NAME              "${SSG_ANDROID_VERSION_NAME}"
        QT_ANDROID_VERSION_CODE              ${SSG_ANDROID_VERSION_CODE}
        QT_ANDROID_PACKAGE_SOURCE_DIR        "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_MIN_SDK_VERSION           28
        QT_ANDROID_TARGET_SDK_VERSION        34
        QT_ANDROID_COMPILE_SDK_VERSION       ${SSG_ANDROID_COMPILE_SDK}
        QT_ANDROID_SDK_BUILD_TOOLS_REVISION  ${SSG_ANDROID_BUILD_TOOLS}
    )

    # Release APK の署名はビルド後に zipalign + apksigner（build_android_release.ps1 / release.yml）で統一

else()
    # ----- Desktop (Qt Widgets) -----
    # wasm は Qt のターゲットヘルパーが必要（embind のリンク指定・HTML/ローダー生成）
    if(EMSCRIPTEN)
        set(SSG_ADD_EXECUTABLE qt_add_executable)
    else()
        set(SSG_ADD_EXECUTABLE add_executable)
    endif()
    cmake_language(CALL ${SSG_ADD_EXECUTABLE} SolarSystemGazer
        main.cpp
        appsettings.h
        flowlayout.h
        mainwindow.h
        mainwindow.cpp
        solarwidget.h
        solarwidget.cpp
        orbitalcalc.h
        orbitalcalc.cpp
        planetdata.h
        planetdata.cpp
        eventdetector.h
        eventdetector.cpp
        icon_draw.h
        ${APP_EXTRA_SOURCES}
    )
    if(NOT EMSCRIPTEN)
        add_dependencies(SolarSystemGazer generate_icon)
    endif()

    target_link_libraries(SolarSystemGazer PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets
    )
    if(MSVC)
        target_compile_definitions(SolarSystemGazer PRIVATE _USE_MATH_DEFINES)
    endif()

    set_target_properties(SolarSystemGazer PROPERTIES
        WIN32_EXECUTABLE TRUE
    )

    # ----- WebAssembly 固有 -----
    if(EMSCRIPTEN)
        # Qt wasm は DejaVu しか持たないため、日本語が豆腐になる。
        # tools/subset_font.py が生成した UI 使用文字だけのフォントを埋め込む。
        qt_add_resources(SolarSystemGazer "fonts"
            PREFIX "/fonts"
            FILES resources/fonts/NotoSansJP-subset.ttf
        )

        set_target_properties(SolarSystemGazer PROPERTIES
            QT_WASM_INITIAL_MEMORY "64MB"
        )

        # 画像ファイルは読み込まないので、画像形式・アイコン・TLS のプラグインは
        # リンクしない。リンク時の最適化はサイズ優先にする。
        qt_import_plugins(SolarSystemGazer
            EXCLUDE_BY_TYPE imageformats iconengines vectorimageformats tls)
        target_link_options(SolarSystemGazer PRIVATE -Oz)

        foreach(wasm_file index.html)
            configure_file(${CMAKE_CURRENT_SOURCE_DIR}/wasm/${wasm_file}
                           ${CMAKE_CURRENT_BINARY_DIR}/${wasm_file} COPYONLY)
        endforeach()
    endif()
endif()
