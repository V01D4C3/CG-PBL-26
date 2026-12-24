cmake_minimum_required(VERSION 3.16)
project(CabinPBL LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(main main.cpp)

if(MSVC)
    # 源码是 UTF-8；关闭 min/max 宏，避免与 std::min / std::max 冲突。
    target_compile_options(main PRIVATE
        /utf-8 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX)
endif()

if(APPLE)
    find_library(OPENGL_FRAMEWORK OpenGL REQUIRED)
    find_library(GLUT_FRAMEWORK GLUT REQUIRED)
    target_link_libraries(main PRIVATE ${OPENGL_FRAMEWORK} ${GLUT_FRAMEWORK})
    target_compile_definitions(main PRIVATE GL_SILENCE_DEPRECATION)
elseif(WIN32)
    # 课程自带的 32 位 GLUT：third_party/glut/{INCLUDE,LIB,DLL}。
    # 用 VS 构建时平台必须选 Win32/x86，选 x64 会链接失败（LNK1112）。
    set(GLUT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/glut")
    target_sources(main PRIVATE glut_extra_win32.cpp)
    # 仓库自带 glut32.lib 缺 __glut*WithExit 导出，禁用 atexit hack 改走普通入口；
    # 缺的 glutKeyboardUpFunc / glutSpecialUpFunc 由 glut_extra_win32.cpp 转发。
    target_compile_definitions(main PRIVATE GLUT_DISABLE_ATEXIT_HACK)
    target_include_directories(main PRIVATE "${GLUT_ROOT}/INCLUDE")
    target_link_directories(main PRIVATE "${GLUT_ROOT}/LIB")
    target_link_libraries(main PRIVATE opengl32 glu32 glut32)

    # 把 DLL 和 assets 复制到 exe 旁边，双击/调试都能直接运行。
    add_custom_command(TARGET main POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${GLUT_ROOT}/DLL/GLUT32.DLL" "$<TARGET_FILE_DIR:main>"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:main>/assets"
        COMMENT "Copy GLUT32.DLL and assets next to main.exe")
else()
    find_package(OpenGL REQUIRED)
    find_package(GLUT REQUIRED)
    target_link_libraries(main PRIVATE OpenGL::GL GLUT::GLUT)
endif()
