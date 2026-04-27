cmake_minimum_required(VERSION 3.31)
project(MP)

set(CMAKE_CXX_STANDARD 17)

add_executable(MP main.cpp)


# 选择开发包路径
set(FFMPEG_ROOT "../LIBRARY/ffmpeg-master-latest-win64-gpl-shared")
set(SDL3_ROOT "../LIBRARY/SDL3-3.4.0/x86_64-w64-mingw32")
# 配置包含目录
target_include_directories(MP PRIVATE
        ${SDL3_ROOT}/include
        ${FFMPEG_ROOT}/include
        ${CMAKE_SOURCE_DIR}/include
)
# 配置链接目录和库
target_link_directories(MP PRIVATE
        ${SDL3_ROOT}/lib
        ${FFMPEG_ROOT}/lib
)

add_library(Mylib
        ${CMAKE_SOURCE_DIR}/src/ffmpegdecoder.cpp)

target_include_directories(Mylib PUBLIC
        ${CMAKE_SOURCE_DIR}/include
)

message(${CMAKE_SOURCE_DIR})

target_link_libraries(MP PRIVATE
        avformat
        avcodec
        avutil
        swresample
        swscale
        SDL3
        Mylib
)

#运行时拷贝DLL
function(copy_runtime_dlls target dll_glob)
    file(GLOB RUNTIME_DLLS ${dll_glob})
    add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${RUNTIME_DLLS}
            $<TARGET_FILE_DIR:${target}>
    )
endfunction()

copy_runtime_dlls(MP ${FFMPEG_ROOT}/bin/*.dll)
copy_runtime_dlls(MP ${SDL3_ROOT}/bin/*.dll)