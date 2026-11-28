@echo off
setlocal ENABLEDELAYEDEXPANSION

pushd "%~dp0\.."

echo ======================================
echo (1/5) Pulling latest submodules...
echo ======================================
git submodule update --init --recursive

set CMAKE_GENERATOR="Visual Studio 17 2022"

echo ======================================
echo (2/5) Building fmt...
echo ======================================
cmake -G %CMAKE_GENERATOR% -A x64 -S "External/fmt" -B "build/fmt/x64"
cmake --build "build/fmt/x64" --config Debug
cmake --build "build/fmt/x64" --config Release

echo ======================================
echo (3/5) Building Assimp...
echo ======================================
set ASSIMP_BUILD_DIR=build/assimp/x64
cmake -G %CMAKE_GENERATOR% -A x64 -S "External/assimp" -B "%ASSIMP_BUILD_DIR%" -DBUILD_SHARED_LIBS=OFF -DASSIMP_BUILD_ASSIMP_TOOLS=ON -DASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT=ON -DASSIMP_BUILD_ZLIB=ON -DASSIMP_USE_STB_IMAGE_STATIC=ON
cmake --build "%ASSIMP_BUILD_DIR%" --config Debug
cmake --build "%ASSIMP_BUILD_DIR%" --config Release

echo ======================================
echo (4/5) Building Box2D...
echo ======================================
cmake -G %CMAKE_GENERATOR% -A x64 -S "External/box2d" -B "External/box2d/build" -DBOX2D_BUILD_UNIT_TESTS=OFF -DBOX2D_BUILD_TESTBED=OFF
cmake --build "External/box2d/build" --config Debug
cmake --build "External/box2d/build" --config Release

echo ======================================
echo (5/5) Generating VS2026 solution via Premake5...
echo ======================================
"%~dp0..\premake5.exe" vs2026

popd
if not "%1"=="CI" pause
