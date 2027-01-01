cmake_minimum_required(VERSION 3.16)
project(lynx3d VERSION 0.7 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(LYNX_SANITIZE "Build with address and undefined behavior sanitizer" OFF)
if(LYNX_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

set(OpenGL_GL_PREFERENCE GLVND)
find_package(OpenGL REQUIRED)
find_package(GLEW REQUIRED)
find_package(Threads REQUIRED)
find_package(SDL3 REQUIRED CONFIG)
find_package(SDL3_mixer REQUIRED CONFIG)

# ---------------------------------------------------------------------------
# Third party code

# Image loader, only with the formats of the game
add_library(stb STATIC thirdparty/stb/stb_image.c)
target_include_directories(stb SYSTEM PUBLIC thirdparty/stb)
target_compile_definitions(stb PUBLIC STBI_ONLY_JPEG STBI_ONLY_PNG STBI_ONLY_TGA STBI_ONLY_PSD STBI_NO_STDIO)

add_library(enet STATIC
    thirdparty/enet/callbacks.c
    thirdparty/enet/compress.c
    thirdparty/enet/host.c
    thirdparty/enet/list.c
    thirdparty/enet/packet.c
    thirdparty/enet/peer.c
    thirdparty/enet/protocol.c
    thirdparty/enet/unix.c
    thirdparty/enet/win32.c)
target_include_directories(enet SYSTEM PUBLIC thirdparty/enet/include)
if(WIN32)
    target_link_libraries(enet PUBLIC ws2_32 winmm)
else()
    target_compile_definitions(enet PRIVATE
        HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1
        HAS_INET_PTON=1 HAS_INET_NTOP=1 HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
endif()

if(MSVC)
    target_compile_options(enet PRIVATE /wd5287) # different enums are combined with |
endif()

# ---------------------------------------------------------------------------
# Lynx

add_library(lynxflags INTERFACE)
if(MSVC)
    target_compile_options(lynxflags INTERFACE /W3 /utf-8 /wd4244 /wd4305)
    target_compile_definitions(lynxflags INTERFACE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(lynxflags INTERFACE -Wall -Wextra -Wno-unused-parameter)
endif()

# Basic stuff without any dependencies
add_library(lynxbase STATIC
    src/Config.cpp
    src/Files.cpp
    src/lynx.cpp
    src/math/matrix.cpp
    src/math/plane.cpp
    src/math/quaternion.cpp
    src/math/vec3.cpp)
target_include_directories(lynxbase PUBLIC src)
target_link_libraries(lynxbase PUBLIC lynxflags)

# Everything that client and server have in common
add_library(lynxcore STATIC
    src/BSPLevel.cpp
    src/ClientHUD.cpp
    src/Settings.cpp
    src/ClientInfo.cpp
    src/Coals.cpp
    src/Decals.cpp
    src/Draw.cpp
    src/Frustum.cpp
    src/GameLogic.cpp
    src/GameObj.cpp
    src/GameObjPlayer.cpp
    src/GameObjProjectile.cpp
    src/GameObjRocket.cpp
    src/GameObjThrown.cpp
    src/GameObjZombie.cpp
    src/Director.cpp
    src/GameZombie.cpp
    src/Casings.cpp
    src/FogFlow.cpp
    src/Gibs.cpp
    src/HotBarrel.cpp
    src/Puddles.cpp
    src/LagCompensation.cpp
    src/Litter.cpp
    src/Rain.cpp
    src/lynxsys.cpp
    src/Model.cpp
    src/ModelMD5.cpp
    src/MoveCheck.cpp
    src/NavGrid.cpp
    src/NetMsg.cpp
    src/Obj.cpp
    src/ParticleSystem.cpp
    src/ParticleSystemBlood.cpp
    src/ParticleSystemDust.cpp
    src/ParticleSystemExplosion.cpp
    src/ParticleSystemFire.cpp
    src/ParticleSystemFlare.cpp
    src/ParticleSystemGlow.cpp
    src/ParticleSystemMuzzle.cpp
    src/ParticleSystemTrail.cpp
    src/ParticleSystemRetro.cpp
    src/ParticleSystemRocket.cpp
    src/PostProcess.cpp
    src/ResourceManager.cpp
    src/Scoreboard.cpp
    src/Server.cpp
    src/Shader.cpp
    src/Sound.cpp
    src/Ears.cpp
    src/TextureCompress.cpp
    src/Stream.cpp
    src/Think.cpp
    src/Weapon.cpp
    src/Trigger.cpp
    src/Shot.cpp
    src/World.cpp)
target_link_libraries(lynxcore PUBLIC
    lynxbase enet stb
    GLEW::GLEW OpenGL::GL
    SDL3::SDL3 SDL3_mixer::SDL3_mixer
    Threads::Threads)

# Everything of the game client except main.cpp, also for the tests
add_library(lynxclient STATIC
    src/Client.cpp
    src/ClientWeapon.cpp
    src/Console.cpp
    src/Dust.cpp
    src/Font.cpp
    src/Grime.cpp
    src/Haze.cpp
    src/Menu.cpp
    src/Mixer.cpp
    src/NetGraph.cpp
    src/NetStats.cpp
    src/Renderer.cpp
    src/Screenshot.cpp
    src/WorldClient.cpp)
target_link_libraries(lynxclient PUBLIC lynxcore)

# Game client (and server)
add_executable(lynx3d src/main.cpp)
target_link_libraries(lynx3d PRIVATE lynxclient)

# The git hash is the version, main.cpp prints it at the start, and it is in the main menu
set(LYNX_BUILD "unknown")
if(EXISTS ${CMAKE_SOURCE_DIR}/.git/logs/HEAD)
    execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE LYNX_BUILD OUTPUT_STRIP_TRAILING_WHITESPACE)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS .git/logs/HEAD) # new after every commit
endif()
set_source_files_properties(src/main.cpp src/Menu.cpp PROPERTIES COMPILE_DEFINITIONS "LYNX_BUILD=\"${LYNX_BUILD}\"")

# Dedicated server
add_executable(lynx3dsv src/mainsv.cpp)
target_link_libraries(lynx3dsv PRIVATE lynxcore)

# The Linux package has its libraries in lib/, the programs also find them without start.sh
if(UNIX AND NOT APPLE)
    set_target_properties(lynx3d lynx3dsv PROPERTIES BUILD_RPATH "$ORIGIN/lib")
endif()

# Level compiler
add_executable(kdcompile tools/kdcompile/kdcompile.cpp src/KDTree.cpp)
target_link_libraries(kdcompile PRIVATE lynxbase)

# "cmake --build build --target run" starts the game in the right folder
add_custom_target(run
    COMMAND lynx3d
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/game
    USES_TERMINAL)

# ---------------------------------------------------------------------------
# Tests

include(CTest)
if(BUILD_TESTING)
    add_executable(lynxtest tests/lynxtest.cpp src/KDTree.cpp)
    target_link_libraries(lynxtest PRIVATE lynxclient)
    add_test(NAME lynxtest COMMAND lynxtest
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/game)
    # Draws the menu and a game without a window
    add_executable(rendertest tests/rendertest.cpp)
    target_link_libraries(rendertest PRIVATE lynxclient)
    add_test(NAME rendertest COMMAND rendertest
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/game)
    set_tests_properties(rendertest PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600) # 77: no OpenGL 3.3 here
endif()
