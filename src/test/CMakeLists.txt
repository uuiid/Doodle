add_executable(
        doodle_kitsu_supplement_test
        test_main.cpp
        kitsu_supplement_test.cpp
        test_exe_runner.cpp
        test_reg.cpp
        sql/test_debug_sql.cpp
        sql/test_cte.cpp
        sql/test_column_name.cpp
        sql/test_sql_shape.cpp
        http/test_http_sender.cpp
        http/test_sse_body.cpp
        http/test_sse_util.cpp
        http/test_chunked_body.cpp
        ai_client/test_seedance2_request_sender.cpp
        ai_client/test_seedance2_client.cpp
        ai_client/test_apipy_request_sender.cpp
        ai_client/test_apipy_image_client.cpp
        ai_client/test_kmt_request_sender.cpp
        ai_client/test_kmt_image_client.cpp
        ai_client/test_sand_request_sender.cpp
        ai_client/test_sand_client.cpp
        ai_client/test_kling_request_sender.cpp
        ai_client/test_kling_client.cpp
        ai_client/test_pai_request_sender.cpp
        ai_client/test_pai_client.cpp
        ${PROJECT_SOURCE_DIR}/src/DoodleExe.manifest
        ${PROJECT_SOURCE_DIR}/src/icon.ico
        ${PROJECT_SOURCE_DIR}/src/win_exe.rc
)

set_target_properties(doodle_kitsu_supplement_test
        PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

target_include_directories(doodle_kitsu_supplement_test
        PRIVATE
        ${PROJECT_SOURCE_DIR}/src
        ${PROJECT_SOURCE_DIR}/src/exe_gui)

target_link_libraries(doodle_kitsu_supplement_test
        PUBLIC
        mimalloc
        doodle_lib
        PRIVATE
        unofficial::sqlite3::sqlite3
        OpenSSL::SSL
        OpenSSL::Crypto
        TBB::tbb
)

target_compile_definitions(doodle_kitsu_supplement_test
        PUBLIC
        CRTDBG_MAP_ALLOC
)

target_compile_options(doodle_kitsu_supplement_test PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/bigobj>
        $<$<CXX_COMPILER_ID:MSVC>:/MP>)

find_program(
        crashpad_handler_exe
        NAMES crashpad_handler.exe
        HINTS
        $<$<CONFIG:Debug>:${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/debug/tools>
        $<$<CONFIG:Release>:${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/tools>
)

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
        add_custom_command(
                TARGET doodle_kitsu_supplement_test
                POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE_DIR:doodle_kitsu_supplement_test>/zlibd1.dll $<TARGET_FILE_DIR:doodle_kitsu_supplement_test>/zlib1.dll
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${crashpad_handler_exe} $<TARGET_FILE_DIR:doodle_kitsu_supplement_test>
        )
endif()

add_custom_command(
        TARGET doodle_kitsu_supplement_test
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<IF:$<CONFIG:Debug>,${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/debug/bin/onnxruntime_providers_cuda.dll,${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/bin/onnxruntime_providers_cuda.dll>"
                "$<TARGET_FILE_DIR:doodle_kitsu_supplement_test>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<IF:$<CONFIG:Debug>,${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/debug/bin/onnxruntime_providers_shared.dll,${CMAKE_BINARY_DIR}/vcpkg_installed/x64-windows/bin/onnxruntime_providers_shared.dll>"
                "$<TARGET_FILE_DIR:doodle_kitsu_supplement_test>"
)

add_test(NAME doodle_kitsu_supplement_test COMMAND doodle_kitsu_supplement_test --selftest)
