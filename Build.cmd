@echo off
setlocal EnableExtensions
chcp 65001 >nul
title OneStep - Derleme Araci
cd /d "%~dp0"

:select_version
cls
echo ====================================================
echo            OneStep - Minecraft DLL Derleyici
echo ====================================================
echo.
echo Derlemek istediginiz Minecraft Fabric surumunu secin:
echo.
echo   [1] 1.21.1
echo   [2] 1.21.4
echo   [3] 1.21.8
echo   [4] 1.21.11   (Varsayilan / Ana hedef)
echo   [5] 26.1
echo   [6] 26.1.1
echo   [7] 26.1.2
echo   [8] Tum surumler (7 hedef)
echo   [0] Cikis
echo.
set "VER_CHOICE="
set /p "VER_CHOICE=Seciminiz [4]: "
if "%VER_CHOICE%"=="" set "VER_CHOICE=4"

set "MC_VER="
set "ALL_VERS=0"
if "%VER_CHOICE%"=="0" exit /b 0
if "%VER_CHOICE%"=="1" set "MC_VER=1.21.1"
if "%VER_CHOICE%"=="2" set "MC_VER=1.21.4"
if "%VER_CHOICE%"=="3" set "MC_VER=1.21.8"
if "%VER_CHOICE%"=="4" set "MC_VER=1.21.11"
if "%VER_CHOICE%"=="5" set "MC_VER=26.1"
if "%VER_CHOICE%"=="6" set "MC_VER=26.1.1"
if "%VER_CHOICE%"=="7" set "MC_VER=26.1.2"
if "%VER_CHOICE%"=="8" set "ALL_VERS=1"

if "%ALL_VERS%"=="0" if "%MC_VER%"=="" (
    echo.
    echo Gecersiz secim! Lutfen 0-8 arasi bir sayi girin.
    timeout /t 2 >nul
    goto select_version
)

:select_mode
echo.
echo Derleme modunu secin:
echo.
if "%ALL_VERS%"=="1" (
    echo   [1] Release - Arttirimli / Imzasiz  (Varsayilan)
    echo   [2] Release - Temiz yeniden derleme (-Clean)
) else (
    echo   [1] Release - Hizli / Imzasiz       (Varsayilan)
    echo   [2] Release - Temiz yeniden derleme (-Clean)
    echo   [3] Dev     - Onceki DLL yedekli
    echo   [4] Test    - Debug Test DLL (Onestep-TEST.dll)
)
echo   [0] Surum secimine don
echo.
set "MODE_CHOICE="
set /p "MODE_CHOICE=Mod [1]: "
if "%MODE_CHOICE%"=="" set "MODE_CHOICE=1"
if "%MODE_CHOICE%"=="0" goto select_version

echo.
echo ----------------------------------------------------
if "%ALL_VERS%"=="1" (
    if "%MODE_CHOICE%"=="1" (
        echo Tum 7 surum icin Release derlemesi baslatiliyor...
        powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\Build-Release.ps1" -AllMinecraftVersions -SkipSign
    ) else if "%MODE_CHOICE%"=="2" (
        echo Tum 7 surum icin temiz Release derlemesi baslatiliyor...
        powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\Build-Release.ps1" -AllMinecraftVersions -Clean -SkipSign
    ) else (
        echo Gecersiz mod secimi!
        goto select_mode
    )
) else (
    if "%MODE_CHOICE%"=="1" (
        echo Fabric %MC_VER% icin Release derlemesi baslatiliyor...
        powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\Build-Release.ps1" -MinecraftVersion "%MC_VER%" -SkipSign
    ) else if "%MODE_CHOICE%"=="2" (
        echo Fabric %MC_VER% icin temiz Release derlemesi baslatiliyor...
        powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\Build-Release.ps1" -MinecraftVersion "%MC_VER%" -Clean -SkipSign
    ) else if "%MODE_CHOICE%"=="3" (
        echo Fabric %MC_VER% icin Dev derlemesi baslatiliyor...
        powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\Build-Dev.ps1" -MinecraftVersion "%MC_VER%"
    ) else if "%MODE_CHOICE%"=="4" (
        echo Fabric %MC_VER% icin Debug Test DLL derlemesi baslatiliyor...
        powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Build-Test.ps1" -MinecraftVersion "%MC_VER%"
    ) else (
        echo Gecersiz mod secimi!
        goto select_mode
    )
)

set "BUILD_EXIT=%ERRORLEVEL%"
echo ----------------------------------------------------
if "%BUILD_EXIT%"=="0" (
    echo [BASARILI] Derleme tamamlandi.
) else (
    echo [HATA] Derleme basarisiz oldu (cikis kodu: %BUILD_EXIT%).
)
echo.
pause
exit /b %BUILD_EXIT%
