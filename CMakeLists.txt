cmake_minimum_required(VERSION 3.14)
project(AquaLife C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# Assimp configuration: static build with OBJ, FBX, and glTF/GLB importers
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
set(ASSIMP_INSTALL OFF CACHE BOOL "" FORCE)
set(ASSIMP_NO_EXPORT ON CACHE BOOL "" FORCE)
set(ASSIMP_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ZLIB ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_OBJ_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_FBX_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_GLTF_IMPORTER ON CACHE BOOL "" FORCE)

FetchContent_Declare(
    assimp
    URL https://github.com/assimp/assimp/archive/refs/tags/v6.0.6.tar.gz
)
FetchContent_MakeAvailable(assimp)

add_executable(aqualife
    src/main.cpp
    src/common.cpp
    src/fish.cpp
    src/environment.cpp
    src/water.cpp
    src/particles.cpp
    src/decor.cpp
    src/room.cpp
    src/tunnel.cpp
    src/model_loader.cpp
    src/environment_assets.cpp
    src/visitors.cpp
    src/shader_pipeline.cpp
    third_party/glad/src/glad.c
)

target_include_directories(aqualife PRIVATE include third_party/stb third_party/glad/include)

if(WIN32)
    target_link_libraries(aqualife PRIVATE assimp freeglut opengl32 glu32)
else()
    target_link_libraries(aqualife PRIVATE assimp glut GL GLU)
endif()