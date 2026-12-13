@echo off
setlocal enabledelayedexpansion
rem NEXTDoom (KS3): builds the core in a fresh Vivado, then copies the
rem bitstream to any Next SD card it finds (TBBLUE.FW or \machines), into
rem \machines\nextdoom (made if missing, with its core.cfg, core.nxi and the
rem game programs), and makes \doom, \heretic, \hexen, \strife, \wolf3d
rem and \duke3d for the game files.
rem A SoundFont in sdcard\machines\nextdoom (.sf2, the instruments for General MIDI
rem music) goes to the SD card too, but not into the release.
rem This file is named for the version (build_all_0.12.bat now) and is renamed
rem with every one.
rem It also makes a release named after the version in fw\main.c:
rem release\ZXNEXT-Doom v0.12\ (the files as they go on the SD card) and
rem release\ZXNEXT-Doom v0.12.zip.
rem Vivado's output goes to vivado\build\vivado.log too.
rem If the build fails, vivado\build\utilization_synth_hier.rpt says how
rem big each part came out (it is written before placing).
rem Made by Claude for Tyke's Retro Port Lab builds.
cd /d "%~dp0vivado"

rem ---- find Vivado (PATH first, then the usual install folders)
set VIV=
where vivado.bat >nul 2>&1 && set VIV=vivado
if not defined VIV for /d %%D in (D:\AMDDesignTools\* C:\AMDDesignTools\* E:\AMDDesignTools\* C:\Xilinx\Vivado\* D:\Xilinx\Vivado\* C:\Xilinx\* D:\Xilinx\*) do (
	if exist "%%D\Vivado\bin\vivado.bat" set "VIV=%%D\Vivado\bin\vivado.bat"
	if exist "%%D\bin\vivado.bat" set "VIV=%%D\bin\vivado.bat"
)
if not defined VIV (
	echo Vivado not found. Run this from a Vivado command prompt, or add its bin folder to PATH.
	pause & exit /b 1
)
echo Vivado: !VIV!

rem ---- the release name: VERSION in fw\main.c ("NEXTDoom 0.12" -> ZXNEXT-Doom v0.12)
set REL=
for /f tokens^=2^ delims^=^" %%V in ('findstr /c:"#define VERSION " "..\fw\main.c"') do set "REL=%%V"
if not defined REL set "REL=NEXTDoom 0.0"
rem ("NEXTDoom 0.12" -> ZXNEXT-Doom v0.12: every release zip is ZXNEXT-<Machine> v<version>.zip)
for /f "tokens=2" %%A in ("!REL!") do set "VER=%%A"
set "REL=ZXNEXT-Doom v!VER!"
echo Release: !REL!
set FAILED=

echo.
echo ===== NEXTDoom =====
if not exist "build\" mkdir "build"
if exist "build\nextdoom.bit" del "build\nextdoom.bit"
call "!VIV!" -mode batch -nojournal -log build\vivado.log -source build.tcl
if not exist "build\nextdoom.bit" ( echo *** NEXTDOOM FAILED *** & set "FAILED=!FAILED! NEXTDoom" )

if exist "build\nextdoom.bit" (
	echo.
	echo ===== release\!REL! =====
	if not exist "..\release\!REL!\machines\nextdoom\" mkdir "..\release\!REL!\machines\nextdoom"
	if not exist "..\release\!REL!\machines\nextdoom\games\" mkdir "..\release\!REL!\machines\nextdoom\games"
	if not exist "..\release\!REL!\doom\" mkdir "..\release\!REL!\doom"
	if not exist "..\release\!REL!\heretic\" mkdir "..\release\!REL!\heretic"
	if not exist "..\release\!REL!\hexen\" mkdir "..\release\!REL!\hexen"
	if not exist "..\release\!REL!\strife\" mkdir "..\release\!REL!\strife"
	if not exist "..\release\!REL!\wolf3d\" mkdir "..\release\!REL!\wolf3d"
	if not exist "..\release\!REL!\duke3d\" mkdir "..\release\!REL!\duke3d"
	copy /y "build\nextdoom.bit" "..\release\!REL!\machines\nextdoom\core3.bit" >nul
	copy /y "..\sdcard\machines\nextdoom\core.cfg" "..\release\!REL!\machines\nextdoom\" >nul
	if exist "..\sdcard\machines\nextdoom\core.nxi" copy /y "..\sdcard\machines\nextdoom\core.nxi" "..\release\!REL!\machines\nextdoom\" >nul
	copy /y "..\game\bin\*.bin" "..\release\!REL!\machines\nextdoom\games\" >nul
	copy /y "..\sdcard\doom\*.txt" "..\release\!REL!\doom\" >nul
	copy /y "..\sdcard\heretic\*.txt" "..\release\!REL!\heretic\" >nul
	copy /y "..\sdcard\hexen\*.txt" "..\release\!REL!\hexen\" >nul
	copy /y "..\sdcard\strife\*.txt" "..\release\!REL!\strife\" >nul
	copy /y "..\sdcard\wolf3d\*.txt" "..\release\!REL!\wolf3d\" >nul
	copy /y "..\sdcard\duke3d\*.txt" "..\release\!REL!\duke3d\" >nul
	rem (the licence of the engine Duke Nukem 3D runs on has to go with it)
	copy /y "..\game\duke3d\BUILDLIC.txt" "..\release\!REL!\BUILDLIC.TXT" >nul
	copy /y "..\README.md" "..\release\!REL!\" >nul
	if exist "..\release\!REL!.zip" del "..\release\!REL!.zip"
	powershell -NoProfile -Command "Compress-Archive -Path '..\release\!REL!\*' -DestinationPath '..\release\!REL!.zip' -Force" && echo   release\!REL!.zip
)

echo.
echo ===== copying to SD cards =====
set FOUND=
rem (a Next card: TBBLUE.FW at its root, or a \machines folder)
for %%L in (D E F G H I J K L M N O P Q R S T U V W X Y Z) do (
 set CARD=
 if exist "%%L:\TBBLUE.FW" set CARD=1
 if exist "%%L:\machines\" set CARD=1
 if "!CARD!"=="1" (
	set FOUND=1
	echo SD card on %%L:
	if exist "build\nextdoom.bit" (
		if not exist "%%L:\machines\nextdoom\" mkdir "%%L:\machines\nextdoom"
		copy /y "build\nextdoom.bit" "%%L:\machines\nextdoom\core3.bit" >nul && echo   machines\nextdoom\core3.bit
		copy /y "..\sdcard\machines\nextdoom\core.cfg" "%%L:\machines\nextdoom\" >nul
		if not exist "%%L:\machines\nextdoom\games\" mkdir "%%L:\machines\nextdoom\games"
		copy /y "..\game\bin\*.bin" "%%L:\machines\nextdoom\games\" >nul && echo   machines\nextdoom\games
		if exist "..\sdcard\machines\nextdoom\core.nxi" if not exist "%%L:\machines\nextdoom\core.nxi" copy /y "..\sdcard\machines\nextdoom\core.nxi" "%%L:\machines\nextdoom\" >nul
		for %%S in ("..\sdcard\machines\nextdoom\*.sf2") do if not exist "%%L:\machines\nextdoom\%%~nxS" copy /y "%%S" "%%L:\machines\nextdoom\" >nul && echo   machines\nextdoom\%%~nxS
		if not exist "%%L:\doom\" mkdir "%%L:\doom"
		if not exist "%%L:\heretic\" mkdir "%%L:\heretic"
		if not exist "%%L:\hexen\" mkdir "%%L:\hexen"
		if not exist "%%L:\strife\" mkdir "%%L:\strife"
		if not exist "%%L:\wolf3d\" mkdir "%%L:\wolf3d"
		if not exist "%%L:\duke3d\" mkdir "%%L:\duke3d"
	)
) )
if not defined FOUND echo No Next SD card found: copy vivado\build\nextdoom.bit to \machines\nextdoom\core3.bit by hand.
echo.
if defined FAILED ( echo FAILED:!FAILED!  -- tell Claude, and send vivado\build\ reports if asked ) else echo Build OK: !REL!
pause
