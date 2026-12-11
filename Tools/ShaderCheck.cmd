@echo off
setlocal

rem Offline-compiles engine HLSL entry points with Slang to SPIR-V and prints
rem only failures (plus a summary), so shader breakage shows up without booting.
rem
rem Usage: Tools\ShaderCheck.cmd [-warnings]
rem   -warnings   also print slangc warning lines for failing entries
rem
rem Entry table: one "call :Check <file> <entry> <stage>" line per entry point.
rem   file   shader file under Source\Engine\shaders
rem   entry  entry function name
rem   stage  vertex | pixel | compute
rem   -D _VERTEX / -D _PIXEL are added by stage, mirroring ShaderCompiler.cpp.
rem   Include-only files (Common, CommonScene, Lighting, Shadows, ForwardPlus,
rem   Outline, CommonShared.h) are not listed. Files with no entry point
rem   (DefaultGGX.px.hlsl, Whitebox.px.hlsl) are not listed either.
rem
rem   file                       entry    stage
rem   ---------------------------------------------
rem   Default2D.vx.hlsl          main     vertex
rem   Default2D.px.hlsl          main     pixel
rem   DefaultPost.vx.hlsl        main     vertex
rem   DefaultPost.px.hlsl        main     pixel
rem   DefaultVertex.vx.hlsl      main     vertex
rem   DebugPass.px.hlsl          main     pixel
rem   DefaultGGX_Debug.px.hlsl   main     pixel
rem   DefaultGGX_Opaque.px.hlsl  main     pixel
rem   ObjectId.px.hlsl           main     pixel
rem   OpaquePass.px.hlsl         main     pixel
rem   OutlineComposite.px.hlsl   main     pixel
rem   OutlineJfaInit.px.hlsl     main     pixel
rem   OutlineJfaStep.px.hlsl     main     pixel
rem   OutlineMask.px.hlsl        main     pixel
rem   Whitebox_Opaque.px.hlsl    main     pixel
rem   Error.hlsl                 main     vertex
rem   Error.hlsl                 main     pixel
rem   ForwardPlus_Cull.hlsl      main     compute

set SHOW_WARN=0
if /i "%~1"=="-warnings" set SHOW_WARN=1

set ROOT=%~dp0..
set SHADER_DIR=%ROOT%\Source\Engine\shaders
set OUT_DIR=%TEMP%\shadercheck
set SLANGC=%VULKAN_SDK%\Bin\slangc.exe

if "%VULKAN_SDK%"=="" (
    echo [ShaderCheck] VULKAN_SDK is not set. Install the Vulkan SDK and set VULKAN_SDK to its root.
    exit /b 1
)
if not exist "%SLANGC%" (
    echo [ShaderCheck] Missing slangc: %SLANGC%
    echo [ShaderCheck] Check that VULKAN_SDK points at the Vulkan SDK root ^(contains Bin\slangc.exe^).
    exit /b 1
)
if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"

set PASS=0
set FAIL=0

call :Check Default2D.vx.hlsl main vertex
call :Check Default2D.px.hlsl main pixel
call :Check DefaultPost.vx.hlsl main vertex
call :Check DefaultPost.px.hlsl main pixel
call :Check DefaultVertex.vx.hlsl main vertex
call :Check DebugPass.px.hlsl main pixel
call :Check DefaultGGX_Debug.px.hlsl main pixel
call :Check DefaultGGX_Opaque.px.hlsl main pixel
call :Check ObjectId.px.hlsl main pixel
call :Check OpaquePass.px.hlsl main pixel
call :Check OutlineComposite.px.hlsl main pixel
call :Check OutlineJfaInit.px.hlsl main pixel
call :Check OutlineJfaStep.px.hlsl main pixel
call :Check OutlineMask.px.hlsl main pixel
call :Check Whitebox_Opaque.px.hlsl main pixel
call :Check Error.hlsl main vertex
call :Check Error.hlsl main pixel
call :Check ForwardPlus_Cull.hlsl main compute

echo.
echo [ShaderCheck] %PASS% passed, %FAIL% failed
if %FAIL% gtr 0 exit /b 1
exit /b 0

rem ---------------------------------------------------------------------------
rem :Check <file> <entry> <stage>
rem Runs slangc for one entry point. Prints OK/FAIL and, on failure, the
rem slangc output (warning lines are dropped unless -warnings was passed).
rem ---------------------------------------------------------------------------
:Check
set "NAME=%~n1_%~3"
set "LOG=%OUT_DIR%\%NAME%.log"
set "STAGE=%~3"
set "DEFINE="
if /i "%~3"=="vertex" set "DEFINE=-D _VERTEX"
rem LIGHTING_MODEL is a per-material define the engine passes for pixel shaders
rem (MaterialResource.cpp uses PBR); Common.hlsl only defaults it under VS_COMPILE.
if /i "%~3"=="pixel" set "DEFINE=-D _PIXEL -D LIGHTING_MODEL=LIGHTING_MODEL_PBR"

set "SPV=%OUT_DIR%\%NAME%.spv"
if exist "%SPV%" del "%SPV%"

"%SLANGC%" "%SHADER_DIR%\%~1" -entry %~2 -stage %STAGE% -target spirv -profile spirv_1_4 -matrix-layout-column-major -I "%SHADER_DIR%" %DEFINE% -o "%SPV%" > "%LOG%" 2>&1

rem slangc can exit 0 after reporting errors, so also fail on an error line
rem in the log or a missing output file.
set "RC=0"
if errorlevel 1 set "RC=1"
findstr /b /c:"error" "%LOG%" >nul 2>&1 && set "RC=1"
if not exist "%SPV%" set "RC=1"

if not "%RC%"=="0" (
    set /a FAIL+=1
    echo FAIL %~1:%~2 ^(%~3^)
    if %SHOW_WARN%==1 (
        type "%LOG%"
    ) else (
        rem Keep error lines and their "-->" location lines; drop warnings and source context.
        findstr /b /c:"error" /c:"-->" "%LOG%"
    )
) else (
    set /a PASS+=1
    echo OK %~1:%~2 ^(%~3^)
)
exit /b 0
