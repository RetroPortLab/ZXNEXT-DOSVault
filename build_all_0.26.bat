@echo off
setlocal enabledelayedexpansion
rem NEXTDOSVAULT (KS3): builds the core in a fresh Vivado, then copies the
rem bitstream to any Next SD card it finds (TBBLUE.FW or \machines), into
rem \machines\nextdosvault (made if missing, with its core.cfg, core.nxi and the
rem game programs), and makes \nextdosvault with a folder in it for each game's
rem files (the folders of sdcard\nextdosvault).
rem A SoundFont in sdcard\machines\nextdosvault (.sf2, the instruments for General MIDI
rem music) goes to the SD card too, but not into the release.
rem This file is named for the version (build_all_0.26.bat now) and is renamed
rem with every one.
rem It also makes a release named after the version in fw\main.c:
rem release\ZXNEXT-DOSVAULT v0.26\ (the files as they go on the SD card) and
rem release\ZXNEXT-DOSVAULT v0.26.zip.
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

rem ---- the release name: VERSION in fw\main.c ("NEXTDOSVAULT 0.26" -> ZXNEXT-DOSVAULT v0.26)
set REL=
for /f tokens^=2^ delims^=^" %%V in ('findstr /c:"#define VERSION " "..\fw\main.c"') do set "REL=%%V"
if not defined REL set "REL=NEXTDOSVAULT 0.0"
rem ("NEXTDOSVAULT 0.26" -> ZXNEXT-DOSVAULT v0.26: every release zip is ZXNEXT-<Machine> v<version>.zip)
for /f "tokens=2" %%A in ("!REL!") do set "VER=%%A"
set "REL=ZXNEXT-DOSVAULT v!VER!"
echo Release: !REL!
set FAILED=

echo.
echo ===== NEXTDOSVAULT =====
if not exist "build\" mkdir "build"
if exist "build\nextdosvault.bit" del "build\nextdosvault.bit"
call "!VIV!" -mode batch -nojournal -log build\vivado.log -source build.tcl
if not exist "build\nextdosvault.bit" ( echo *** NEXTDOSVAULT FAILED *** & set "FAILED=!FAILED! NEXTDOSVAULT" )

if exist "build\nextdosvault.bit" (
	echo.
	echo ===== release\!REL! =====
	if not exist "..\release\!REL!\machines\nextdosvault\" mkdir "..\release\!REL!\machines\nextdosvault"
	if not exist "..\release\!REL!\machines\nextdosvault\games\" mkdir "..\release\!REL!\machines\nextdosvault\games"
	copy /y "build\nextdosvault.bit" "..\release\!REL!\machines\nextdosvault\core3.bit" >nul
	copy /y "..\sdcard\machines\nextdosvault\core.cfg" "..\release\!REL!\machines\nextdosvault\" >nul
	if exist "..\sdcard\machines\nextdosvault\core.nxi" copy /y "..\sdcard\machines\nextdosvault\core.nxi" "..\release\!REL!\machines\nextdosvault\" >nul
	copy /y "..\game\bin\*.bin" "..\release\!REL!\machines\nextdosvault\games\" >nul
	copy /y "..\sdcard\machines\nextdosvault\pilink.bin" "..\release\!REL!\machines\nextdosvault\" >nul
	for /d %%G in ("..\sdcard\nextdosvault\*") do (
		if not exist "..\release\!REL!\nextdosvault\%%~nxG\" mkdir "..\release\!REL!\nextdosvault\%%~nxG"
		copy /y "%%G\*.txt" "..\release\!REL!\nextdosvault\%%~nxG\" >nul
	)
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
	if exist "build\nextdosvault.bit" (
		if not exist "%%L:\machines\nextdosvault\" mkdir "%%L:\machines\nextdosvault"
		copy /y "build\nextdosvault.bit" "%%L:\machines\nextdosvault\core3.bit" >nul && echo   machines\nextdosvault\core3.bit
		copy /y "..\sdcard\machines\nextdosvault\core.cfg" "%%L:\machines\nextdosvault\" >nul
		if not exist "%%L:\machines\nextdosvault\games\" mkdir "%%L:\machines\nextdosvault\games"
		copy /y "..\game\bin\*.bin" "%%L:\machines\nextdosvault\games\" >nul && echo   machines\nextdosvault\games
		copy /y "..\sdcard\machines\nextdosvault\pilink.bin" "%%L:\machines\nextdosvault\" >nul && echo   machines\nextdosvault\pilink.bin
		if exist "..\sdcard\machines\nextdosvault\core.nxi" if not exist "%%L:\machines\nextdosvault\core.nxi" copy /y "..\sdcard\machines\nextdosvault\core.nxi" "%%L:\machines\nextdosvault\" >nul
		for %%S in ("..\sdcard\machines\nextdosvault\*.sf2") do if not exist "%%L:\machines\nextdosvault\%%~nxS" copy /y "%%S" "%%L:\machines\nextdosvault\" >nul && echo   machines\nextdosvault\%%~nxS
		for /d %%G in ("..\sdcard\nextdosvault\*") do if not exist "%%L:\nextdosvault\%%~nxG\" mkdir "%%L:\nextdosvault\%%~nxG"
		rem (Tyke's own Quake files, for testing on his card only: never in the release)
		for %%P in (PAK0 PAK1) do if exist "D:\MSV2 bakcup sd\quake\%%P.PAK" if not exist "%%L:\nextdosvault\quake\id1\%%P.PAK" (
			if not exist "%%L:\nextdosvault\quake\id1\" mkdir "%%L:\nextdosvault\quake\id1"
			copy /y "D:\MSV2 bakcup sd\quake\%%P.PAK" "%%L:\nextdosvault\quake\id1\%%P.PAK" >nul && echo   nextdosvault\quake\id1\%%P.PAK
		)
	)
) )
if not defined FOUND echo No Next SD card found: copy vivado\build\nextdosvault.bit to \machines\nextdosvault\core3.bit by hand.
echo.
if defined FAILED ( echo FAILED:!FAILED!  -- tell Claude, and send vivado\build\ reports if asked ) else echo Build OK: !REL!
pause
