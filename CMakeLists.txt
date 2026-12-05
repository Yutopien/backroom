cmake_minimum_required(VERSION 3.20)
project(Backrooms LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    add_compile_options(/utf-8)
endif()

# 避免 MSBuild 的 FileTracker 在含中文的路径下误报 TRK0002
set(CMAKE_VS_GLOBALS "TrackFileAccess=false")

include_directories("${CMAKE_CURRENT_SOURCE_DIR}/OpenGL/include")

add_executable(Backrooms
    src/main.cpp
    src/Scene.cpp
    OpenGL/src/glad.c
)

target_link_libraries(Backrooms PRIVATE
    $<IF:$<CONFIG:Debug>,${CMAKE_CURRENT_SOURCE_DIR}/OpenGL/libs/glfw3d.lib,${CMAKE_CURRENT_SOURCE_DIR}/OpenGL/libs/glfw3.lib>
    opengl32
)

if (WIN32)
    target_link_libraries(Backrooms PRIVATE imm32)
endif()

add_custom_command(TARGET Backrooms POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
            "$<TARGET_FILE_DIR:Backrooms>/shaders"
    COMMENT "Copying shaders next to the executable"
)

set_target_properties(Backrooms PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin"
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
