@echo off
setlocal
chcp 65001 >nul

pushd "%~dp0"

if not exist "nr_unobstructed_stela.dll" (
    echo [ERROR] nr_unobstructed_stela.dll not found in: %~dp0
    echo Please extract the complete release archive or run tools\build_dll.ps1 first.
    pause
    exit /b 1
)

if not exist "nr_unobstructed_stela.me3" (
    echo [ERROR] nr_unobstructed_stela.me3 not found in: %~dp0
    pause
    exit /b 1
)

set "ME3_EXE=me3"
where me3 >nul 2>&1
if errorlevel 1 (
    if exist "%LOCALAPPDATA%\Programs\garyttierney\me3\bin\me3.exe" (
        set "ME3_EXE=%LOCALAPPDATA%\Programs\garyttierney\me3\bin\me3.exe"
    ) else (
        echo [ERROR] me3 not found on PATH or in %LOCALAPPDATA%\Programs\garyttierney\me3\bin\me3.exe
        echo Please install Mod Engine 3 first: https://github.com/garyttierney/me3
        pause
        exit /b 1
    )
)

echo ============================================================
echo Launching Elden Ring: Nightreign with NR Unobstructed Stela
echo Profile: %~dp0nr_unobstructed_stela.me3
echo ============================================================
"%ME3_EXE%" launch -g nightreign -p "%~dp0nr_unobstructed_stela.me3" --disable-arxan true
set "EXIT_CODE=%ERRORLEVEL%"

if not "%EXIT_CODE%"=="0" (
    echo.
    echo [ERROR] me3 exited with code %EXIT_CODE%.
    pause
)

popd
endlocal
exit /b %EXIT_CODE%
