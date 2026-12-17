@echo off
setlocal ENABLEDELAYEDEXPANSION

pushd "%~dp0\.."

echo ======================================
echo (1/5) Pulling latest submodules...
echo ======================================
git submodule update --init --recursive || goto :fail

rem No -G: CMake picks the newest Visual Studio installed (VS 2026 on the CI runner).
rem Existing build folders keep the generator stored in their CMakeCache.txt.
rem Every step exits on failure, so CI reports the real error here instead of a missing header later.

echo ======================================
echo (2/5) Building fmt...
echo ======================================
cmake -A x64 -S "External/fmt" -B "build/fmt/x64" || goto :fail
cmake --build "build/fmt/x64" --config Debug || goto :fail
cmake --build "build/fmt/x64" --config Release || goto :fail

echo ======================================
echo (3/5) Building Assimp...
echo ======================================
set ASSIMP_BUILD_DIR=build/assimp/x64
cmake -A x64 -S "External/assimp" -B "%ASSIMP_BUILD_DIR%" -DBUILD_SHARED_LIBS=OFF -DASSIMP_BUILD_ASSIMP_TOOLS=ON -DASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT=ON -DASSIMP_BUILD_ZLIB=ON -DASSIMP_USE_STB_IMAGE_STATIC=ON || goto :fail
cmake --build "%ASSIMP_BUILD_DIR%" --config Debug || goto :fail
cmake --build "%ASSIMP_BUILD_DIR%" --config Release || goto :fail

echo ======================================
echo (4/5) Building Box2D...
echo ======================================
cmake -A x64 -S "External/box2d" -B "build/box2d/x64" -DBOX2D_BUILD_UNIT_TESTS=OFF -DBOX2D_BUILD_TESTBED=OFF || goto :fail
cmake --build "build/box2d/x64" --config Debug || goto :fail
cmake --build "build/box2d/x64" --config Release || goto :fail

echo ======================================
echo (5/5) Generating VS2026 solution via Premake5...
echo ======================================
"%~dp0..\premake5.exe" vs2026 || goto :fail

popd
if not "%1"=="CI" pause
exit /b 0

:fail
echo Bootstrap FAILED (see the error above)
popd
if not "%1"=="CI" pause
exit /b 1
