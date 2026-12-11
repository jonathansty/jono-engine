@echo off
setlocal

rem Offline-compiles the engine Slang shaders to SPIR-V and prints only failures
rem (plus a summary), so shader breakage shows up without booting.
rem
rem Usage: Tools\ShaderCheck.cmd [-warnings]
rem   -warnings   also print slangc warning lines for failing files
rem
rem Entry points are explicit ([shader("...")] on `main`), so slangc is given no
rem -entry/-stage: it compiles every entry point it finds in the file.
rem LIGHTING_MODEL is a per-material define the engine passes (MaterialResource.cpp
rem uses PBR); it is defined for every file here.
rem
rem Not listed: modules (Common, CommonScene, ForwardPlus, Shadows, Lighting,
rem Outline; they are compiled via import) and the include-only material/pass
rem templates (DefaultGGX.px, Whitebox.px, OpaquePass.px, DebugPass.px), which
rem only compile through DefaultGGX_Opaque / DefaultGGX_Debug / Whitebox_Opaque.
rem
rem Entry table: one "call :Check <file>" line per shader file below.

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

call :Check DebugLine.vx.slang
call :Check DefaultPost.vx.slang
call :Check DefaultVertex.vx.slang
call :Check Error.vx.slang
call :Check DebugLine.px.slang
call :Check DefaultPost.px.slang
call :Check DefaultGGX_Debug.px.slang
call :Check DefaultGGX_Opaque.px.slang
call :Check Whitebox_Opaque.px.slang
call :Check ObjectId.px.slang
call :Check OutlineMask.px.slang
call :Check OutlineJfaInit.px.slang
call :Check OutlineJfaStep.px.slang
call :Check OutlineComposite.px.slang
call :Check Error.px.slang
call :Check ForwardPlus_Cull.cs.slang

echo.
echo [ShaderCheck] %PASS% passed, %FAIL% failed
if %FAIL% gtr 0 exit /b 1
exit /b 0

rem ---------------------------------------------------------------------------
rem :Check <file>
rem Runs slangc for one shader file. Prints OK/FAIL and, on failure, the
rem slangc output (warning lines are dropped unless -warnings was passed).
rem ---------------------------------------------------------------------------
:Check
set "NAME=%~n1"
set "LOG=%OUT_DIR%\%NAME%.log"
set "SPV=%OUT_DIR%\%NAME%.spv"
del /q "%OUT_DIR%\%NAME%*.spv" >nul 2>&1

"%SLANGC%" "%SHADER_DIR%\%~1" -target spirv -profile spirv_1_4 -matrix-layout-column-major -I "%SHADER_DIR%" -D LIGHTING_MODEL=LIGHTING_MODEL_PBR -o "%SPV%" > "%LOG%" 2>&1 < nul

rem slangc can exit 0 after reporting errors, so also fail on an error line
rem in the log or a missing output file. With several entry points in one file
rem slangc suffixes the output name, so accept any %NAME%*.spv.
set "RC=0"
if errorlevel 1 set "RC=1"
findstr /b /c:"error" "%LOG%" >nul 2>&1 && set "RC=1"
set "FOUND=0"
for %%F in ("%OUT_DIR%\%NAME%*.spv") do set "FOUND=1"
if "%FOUND%"=="0" set "RC=1"

if not "%RC%"=="0" (
    set /a FAIL+=1
    echo FAIL %~1
    if %SHOW_WARN%==1 (
        type "%LOG%"
    ) else (
        rem Keep error lines and their "-->" location lines; drop warnings and source context.
        findstr /b /c:"error" /c:"-->" "%LOG%"
    )
) else (
    set /a PASS+=1
    echo OK %~1
)
exit /b 0
