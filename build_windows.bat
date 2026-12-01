@echo off
rem Build De-EsserCIX29 (VST3) on Windows with Visual Studio 2022 (MSVC, x64).
rem
rem   build_windows.bat               Release build, then copy to "C:\Program Files\Common Files\VST3"
rem   build_windows.bat noinstall     build only
rem   build_windows.bat clang         use the ClangCL toolset instead of MSVC
rem   set JUCE_SOURCE_DIR=C:\path\to\JUCE   use a local JUCE checkout instead of fetching it
rem
rem Installing into Common Files needs an Administrator command prompt.
rem Note: JUCE 8 no longer supports MinGW, so MSVC (or ClangCL) is required.

setlocal EnableExtensions
cd /d "%~dp0"

set INSTALL=1
set TOOLSET=
:parse
if "%~1"=="" goto args_done
if /I "%~1"=="noinstall" set INSTALL=0
if /I "%~1"=="clang" set TOOLSET=-T ClangCL
shift
goto parse
:args_done

set BUILD_DIR=build-windows
set JUCE_ARG=
if defined JUCE_SOURCE_DIR set JUCE_ARG=-DJUCE_SOURCE_DIR="%JUCE_SOURCE_DIR%"

cmake -S . -B %BUILD_DIR% -G "Visual Studio 17 2022" -A x64 %TOOLSET% %JUCE_ARG%
if errorlevel 1 goto fail

cmake --build %BUILD_DIR% --config Release --parallel
if errorlevel 1 goto fail

set BUNDLE=%BUILD_DIR%\DeEsserCIX29_artefacts\Release\VST3\De-EsserCIX29.vst3
echo Built: %BUNDLE%

if "%INSTALL%"=="0" goto done

set DEST=%CommonProgramFiles%\VST3
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\De-EsserCIX29.vst3" rmdir /S /Q "%DEST%\De-EsserCIX29.vst3"
xcopy /E /I /Y /Q "%BUNDLE%" "%DEST%\De-EsserCIX29.vst3" >nul
if errorlevel 1 (
    echo.
    echo Could not copy to "%DEST%". Run this script from an Administrator prompt,
    echo or copy "%BUNDLE%" there manually.
    goto fail
)
echo Installed to %DEST%\De-EsserCIX29.vst3

:done
endlocal
exit /b 0

:fail
endlocal
exit /b 1
