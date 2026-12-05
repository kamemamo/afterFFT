cmake_minimum_required(VERSION 3.20)
# 配布したプラグインを古い macOS でも読み込めるように、対応する下限を固定する（project より前に置く）
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "対応する macOS の下限")
project(afterFFT CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# SDK に依存しない解析コア
add_library(afterfft_core STATIC
    core/src/FFT.cpp
    core/src/BandAnalyzer.cpp
)
target_include_directories(afterfft_core PUBLIC core/include)
set_target_properties(afterfft_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(afterfft_core PRIVATE -Wall -Wextra)

enable_testing()
add_executable(afterfft_core_tests core/tests/test_core.cpp)
target_link_libraries(afterfft_core_tests PRIVATE afterfft_core)
add_test(NAME afterfft_core_tests COMMAND afterfft_core_tests)

# WAV を AE プラグインと同じ処理で解析して CSV を出すツール（検証用）
add_executable(afterfft_cli tools/afterfft_cli.cpp)
target_link_libraries(afterfft_cli PRIVATE afterfft_core)

# AE プラグイン本体（macOS のみ）
set(AE_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk" CACHE PATH "After Effects SDK のフォルダ（Examples があるところ）")
set(AE_SDK_EXAMPLES "${AE_SDK_DIR}/Examples")

if(APPLE AND EXISTS "${AE_SDK_EXAMPLES}/Headers/AE_Effect.h")
    set(AFFT_PLUGIN_NAME AfterFFT)
    set(AFFT_SDK_INCLUDES
        "${AE_SDK_EXAMPLES}/Headers"
        "${AE_SDK_EXAMPLES}/Headers/SP"
        "${AE_SDK_EXAMPLES}/Util"
        "${AE_SDK_EXAMPLES}/Resources"
    )

    # PiPL リソースを Rez でコンパイルする
    set(AFFT_RSRC "${CMAKE_CURRENT_BINARY_DIR}/${AFFT_PLUGIN_NAME}.rsrc")
    set(AFFT_REZ_INCLUDES)
    foreach(dir ${AFFT_SDK_INCLUDES})
        list(APPEND AFFT_REZ_INCLUDES -i "${dir}")
    endforeach()
    execute_process(COMMAND xcrun --show-sdk-path OUTPUT_VARIABLE AFFT_MACOS_SDK OUTPUT_STRIP_TRAILING_WHITESPACE)
    add_custom_command(
        OUTPUT "${AFFT_RSRC}"
        COMMAND xcrun Rez -o "${AFFT_RSRC}" -d SystemSevenOrLater=1 -useDF -script Roman -define __MACH__
                ${AFFT_REZ_INCLUDES} -isysroot "${AFFT_MACOS_SDK}"
                "${CMAKE_CURRENT_SOURCE_DIR}/plugin/AfterFFTPiPL.r"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/plugin/AfterFFTPiPL.r"
        COMMENT "PiPL を Rez でコンパイル"
        VERBATIM
    )
    add_custom_target(AfterFFT_pipl DEPENDS "${AFFT_RSRC}")

    add_library(${AFFT_PLUGIN_NAME} MODULE
        plugin/AfterFFT.cpp
        "${AE_SDK_EXAMPLES}/Util/AEGP_SuiteHandler.cpp"
        "${AE_SDK_EXAMPLES}/Util/MissingSuiteError.cpp"
    )
    add_dependencies(${AFFT_PLUGIN_NAME} AfterFFT_pipl)
    target_include_directories(${AFFT_PLUGIN_NAME} PRIVATE plugin ${AFFT_SDK_INCLUDES})
    target_link_libraries(${AFFT_PLUGIN_NAME} PRIVATE afterfft_core "-framework CoreFoundation")
    option(AFFT_DEBUG_LOG "開発用: /tmp/afterfft.log に動作ログを書く" OFF)
    if(AFFT_DEBUG_LOG)
        target_compile_definitions(${AFFT_PLUGIN_NAME} PRIVATE AFFT_DEBUG_LOG)
    endif()
    set_target_properties(${AFFT_PLUGIN_NAME} PROPERTIES
        BUNDLE TRUE
        BUNDLE_EXTENSION plugin
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/plugin/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME ${AFFT_PLUGIN_NAME}
        MACOSX_BUNDLE_GUI_IDENTIFIER "local.afterfft.audiobands"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "0.3.0"
        CXX_VISIBILITY_PRESET hidden
    )
    # PiPL と PkgInfo をバンドルに入れてから、最後に ad-hoc 署名する
    # （MACOSX_PACKAGE_LOCATION を使うと、署名の後にコピーされることがあるため手で入れる）
    add_custom_command(TARGET ${AFFT_PLUGIN_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:${AFFT_PLUGIN_NAME}>/Resources"
        COMMAND ${CMAKE_COMMAND} -E copy "${AFFT_RSRC}" "$<TARGET_BUNDLE_CONTENT_DIR:${AFFT_PLUGIN_NAME}>/Resources/${AFFT_PLUGIN_NAME}.rsrc"
        COMMAND /bin/sh -c "printf eFKTFXTC > \"$<TARGET_BUNDLE_CONTENT_DIR:${AFFT_PLUGIN_NAME}>/PkgInfo\""
        COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:${AFFT_PLUGIN_NAME}>"
        VERBATIM
    )

    # 開発用: ビルドのたびに AE のプラグインフォルダへコピーする（AE はシンボリックリンクをたどらない）
    set(AFFT_INSTALL_DIR "" CACHE PATH "ビルド後に AfterFFT.plugin をコピーするフォルダ（空ならコピーしない）")
    if(AFFT_INSTALL_DIR)
        add_custom_command(TARGET ${AFFT_PLUGIN_NAME} POST_BUILD
            COMMAND rsync -a --delete "$<TARGET_BUNDLE_DIR:${AFFT_PLUGIN_NAME}>/" "${AFFT_INSTALL_DIR}/${AFFT_PLUGIN_NAME}.plugin/"
            COMMENT "AfterFFT.plugin を ${AFFT_INSTALL_DIR} にコピー"
            VERBATIM
        )
    endif()
else()
    message(STATUS "AE SDK が見つからないため、プラグイン本体はビルドしません（${AE_SDK_EXAMPLES}）")
endif()
