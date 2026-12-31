@echo off
setlocal enabledelayedexpansion
rem NEXTDOSVAULT (KS3): builds the core in a fresh Vivado, then copies the
rem bitstream to any Next SD card it finds (TBBLUE.FW or \machines), into
rem \machines\NEXTDOSVault (spelt so, as Tyke wants it; made if missing) with only
rem the core's own files: core3.bit, core.cfg and core.nxi.  Everything else goes in
rem \NEXTDOSVault: the game programs in \NEXTDOSVault\programs, the Pi program
rem (pilink.bin), and a folder for each game's files (the folders of sdcard\nextdosvault).
rem From a card set up before 0.37 it moves the old games folder, pilink.bin and any
rem SoundFont (.sf2) out of the machines folder, and puts both folders' names right.
rem A SoundFont in sdcard\nextdosvault or sdcard\machines\nextdosvault (.sf2, the instruments for General MIDI
rem music) goes to the SD card too, but not into the release.
rem This file is named for the version (build_all_1.02.bat now) and is renamed
rem with every one.
rem It also makes a release named after ..\VERSION (0.67: the one place it is
rem written; corever checks the .bit's version first, NextCores\tools_misc\corever):
rem release\ZXNEXT-DOSVAULT v0.67\ (the files as they go on the SD card) and
rem release\ZXNEXT-DOSVAULT v1.02.zip.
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

rem ---- the release name: ..\VERSION (0.67 -> ZXNEXT-DOSVAULT v0.67: every release zip is ZXNEXT-<Machine> v<version>.zip)
set VER=
set /p VER=<"..\VERSION"
if not defined VER ( echo No VERSION file in the core's folder. & pause & exit /b 1 )
set "VER=!VER: =!"
set "REL=ZXNEXT-DOSVAULT v!VER!"
rem (0.67) the Next cores' shared corever tools (not in this repository)
set "CVDIR=%~dp0..\..\tools_misc\corever"
echo Release: !REL!
set FAILED=

echo.
echo ===== NEXTDOSVAULT =====
if not exist "build\" mkdir "build"
if exist "build\nextdosvault.bit" del "build\nextdosvault.bit"
call "!VIV!" -mode batch -nojournal -log build\vivado.log -source build.tcl
if not exist "build\nextdosvault.bit" ( echo *** NEXTDOSVAULT FAILED *** & set "FAILED=!FAILED! NEXTDOSVAULT" )

rem ---- (0.67) corever must read the version back from the .bit; if not, the
rem file goes nowhere.  (Without the shared tools, the check is skipped.)
if exist "build\nextdosvault.bit" (
	if exist "!CVDIR!\check_version.bat" (
		set SHOWN=
		if exist "build\version.txt" set /p SHOWN=<"build\version.txt"
		call "!CVDIR!\check_version.bat" "build\nextdosvault.bit" "!SHOWN!"
		if errorlevel 1 (
			echo *** VERSION CHECK FAILED: nothing copied ***
			set "FAILED=!FAILED! version"
			move /y "build\nextdosvault.bit" "build\nextdosvault_badversion.bit" >nul
		)
	) else echo corever tools not found: the .bit's version is not checked
)

if exist "build\nextdosvault.bit" (
	echo.
	echo ===== release\!REL! =====
	if exist "..\release\!REL!\" rd /s /q "..\release\!REL!"
	mkdir "..\release\!REL!\machines\NEXTDOSVault"
	mkdir "..\release\!REL!\NEXTDOSVault\programs"
	copy /y "build\nextdosvault.bit" "..\release\!REL!\machines\NEXTDOSVault\core3.bit" >nul
	copy /y "..\sdcard\machines\nextdosvault\core.cfg" "..\release\!REL!\machines\NEXTDOSVault\" >nul
	if exist "..\sdcard\machines\nextdosvault\core.nxi" copy /y "..\sdcard\machines\nextdosvault\core.nxi" "..\release\!REL!\machines\NEXTDOSVault\" >nul
	copy /y "..\game\bin\*.bin" "..\release\!REL!\NEXTDOSVault\programs\" >nul
	rem  (the test programs stay out of the release zip; they go on a card from the build, and show with debug=1)
	for %%T in (hwtest pitest) do if exist "..\release\!REL!\NEXTDOSVault\programs\%%T.bin" del "..\release\!REL!\NEXTDOSVault\programs\%%T.bin"
	copy /y "..\sdcard\nextdosvault\pilink.bin" "..\release\!REL!\NEXTDOSVault\" >nul
	for /d %%G in ("..\sdcard\nextdosvault\*") do (
		if not exist "..\release\!REL!\NEXTDOSVault\%%~nxG\" mkdir "..\release\!REL!\NEXTDOSVault\%%~nxG"
		copy /y "%%G\*.txt" "..\release\!REL!\NEXTDOSVault\%%~nxG\" >nul
		rem (1.01: and ScummVM's own data file for Beneath a Steel Sky)
		if exist "%%G\*.cpt" copy /y "%%G\*.cpt" "..\release\!REL!\NEXTDOSVault\%%~nxG\" >nul
		rem (1.02: and the ones for Lure of the Temptress and Kyrandia)
		if exist "%%G\*.dat" copy /y "%%G\*.dat" "..\release\!REL!\NEXTDOSVault\%%~nxG\" >nul
		rem (0.76: and the folders inside it, a LucasArts adventure each)
		for /d %%H in ("%%G\*") do (
			mkdir "..\release\!REL!\NEXTDOSVault\%%~nxG\%%~nxH"
			copy /y "%%H\*.txt" "..\release\!REL!\NEXTDOSVault\%%~nxG\%%~nxH\" >nul
		)
	)
	rem (the licence of the engine Duke Nukem 3D runs on has to go with it)
	copy /y "..\game\duke3d\BUILDLIC.txt" "..\release\!REL!\BUILDLIC.TXT" >nul
	copy /y "..\README.md" "..\release\!REL!\" >nul
	if exist "..\release\!REL!.zip" del "..\release\!REL!.zip"
	powershell -NoProfile -Command "Compress-Archive -Path '..\release\!REL!\*' -DestinationPath '..\release\!REL!.zip' -Force" && echo   release\!REL!.zip
	rem (the next build's VERSION must not be lower than this)
	>"..\release\last_version.txt" echo !VER!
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
		rem (both folders spelt NEXTDOSVault, also on a card from before 0.37)
		rem  (FAT ignores a rename that only changes case, so go through a temporary name)
		if exist "%%L:\machines\nextdosvault\" ren "%%L:\machines\nextdosvault" "NDV_TMP" 2>nul && ren "%%L:\machines\NDV_TMP" "NEXTDOSVault" 2>nul
		if exist "%%L:\nextdosvault\" ren "%%L:\nextdosvault" "NDV_TMP" 2>nul && ren "%%L:\NDV_TMP" "NEXTDOSVault" 2>nul
		if not exist "%%L:\machines\NEXTDOSVault\" mkdir "%%L:\machines\NEXTDOSVault"
		copy /y "build\nextdosvault.bit" "%%L:\machines\NEXTDOSVault\core3.bit" >nul && echo   machines\NEXTDOSVault\core3.bit
		copy /y "..\sdcard\machines\nextdosvault\core.cfg" "%%L:\machines\NEXTDOSVault\" >nul
		if exist "..\sdcard\machines\nextdosvault\core.nxi" if not exist "%%L:\machines\NEXTDOSVault\core.nxi" copy /y "..\sdcard\machines\nextdosvault\core.nxi" "%%L:\machines\NEXTDOSVault\" >nul
		if not exist "%%L:\NEXTDOSVault\programs\" mkdir "%%L:\NEXTDOSVault\programs"
		copy /y "..\game\bin\*.bin" "%%L:\NEXTDOSVault\programs\" >nul && echo   NEXTDOSVault\programs
		copy /y "..\sdcard\nextdosvault\pilink.bin" "%%L:\NEXTDOSVault\" >nul && echo   NEXTDOSVault\pilink.bin
		rem (what earlier versions put beside the core goes: the old programs and Pi program,
		rem  which are copied afresh above, and a SoundFont, which moves to \NEXTDOSVault)
		if exist "%%L:\machines\NEXTDOSVault\games\" rd /s /q "%%L:\machines\NEXTDOSVault\games" && echo   old machines\NEXTDOSVault\games removed
		if exist "%%L:\machines\NEXTDOSVault\pilink.bin" del "%%L:\machines\NEXTDOSVault\pilink.bin"
		for %%S in ("%%L:\machines\NEXTDOSVault\*.sf2") do (
			if not exist "%%L:\NEXTDOSVault\%%~nxS" ( move /y "%%S" "%%L:\NEXTDOSVault\" >nul && echo   %%~nxS moved to NEXTDOSVault ) else del "%%S"
		)
		for %%S in ("..\sdcard\nextdosvault\*.sf2" "..\sdcard\machines\nextdosvault\*.sf2") do if not exist "%%L:\NEXTDOSVault\%%~nxS" copy /y "%%S" "%%L:\NEXTDOSVault\" >nul && echo   NEXTDOSVault\%%~nxS
		for /d %%G in ("..\sdcard\nextdosvault\*") do (
			if not exist "%%L:\NEXTDOSVault\%%~nxG\" mkdir "%%L:\NEXTDOSVault\%%~nxG"
			if exist "%%G\*.cpt" copy /y "%%G\*.cpt" "%%L:\NEXTDOSVault\%%~nxG\" >nul
			if exist "%%G\*.dat" copy /y "%%G\*.dat" "%%L:\NEXTDOSVault\%%~nxG\" >nul
			for /d %%H in ("%%G\*") do if not exist "%%L:\NEXTDOSVault\%%~nxG\%%~nxH\" mkdir "%%L:\NEXTDOSVault\%%~nxG\%%~nxH"
		)
		rem (Tyke's own Quake files, for testing on his card only: never in the release)
		for %%P in (PAK0 PAK1) do if exist "D:\MSV2 bakcup sd\quake\%%P.PAK" if not exist "%%L:\NEXTDOSVault\quake\id1\%%P.PAK" (
			if not exist "%%L:\NEXTDOSVault\quake\id1\" mkdir "%%L:\NEXTDOSVault\quake\id1"
			copy /y "D:\MSV2 bakcup sd\quake\%%P.PAK" "%%L:\NEXTDOSVault\quake\id1\%%P.PAK" >nul && echo   NEXTDOSVault\quake\id1\%%P.PAK
		)
		rem (Tyke's card only: debug=1 in nextdosvault.cfg, for Show frame rate and the test programs)
		if exist "%%L:\NEXTDOSVault\nextdosvault.cfg" (
			findstr /b /c:"debug=1" "%%L:\NEXTDOSVault\nextdosvault.cfg" >nul || powershell -NoProfile -Command "$f='%%L:\NEXTDOSVault\nextdosvault.cfg'; @(Get-Content $f | Where-Object { $_ -notmatch '^debug=' }) + 'debug=1' | Set-Content -Encoding ascii $f" && echo   debug=1 in NEXTDOSVault\nextdosvault.cfg
		) else ( >"%%L:\NEXTDOSVault\nextdosvault.cfg" echo debug=1)
		rem (Tyke's own Tomb Raider, Fade to Black, Magic Carpet, LucasArts, System Shock, Dune II, Command & Conquer, Red Alert, Pinball Fantasies, Pinball Dreams and Descent files from ..\testdata, for testing on his card only: never in the release)
		for %%T in (tombraider fadeblack magiccarpet lucasarts systemshock dune2 cnc redalert pinball descent descent2 sierra adventures) do if exist "..\..\testdata\%%T\" if not exist "%%L:\NEXTDOSVault\%%T\DATA\" (
			xcopy /e /i /q /y /d "..\..\testdata\%%T" "%%L:\NEXTDOSVault\%%T" >nul && echo   NEXTDOSVault\%%T from testdata
		)
		rem (1.01: Red Alert's are 1.5 GB and C: is nearly full, so they are only in the copy on D:)
		set "RAD=D:\C_Backup\RetroPortLab\NextCores\NEXTDOSVAULT\testdata\redalert"
		if not exist "..\..\testdata\redalert\" if exist "!RAD!\redalert.mix" (
			xcopy /e /i /q /y /d "!RAD!" "%%L:\NEXTDOSVault\redalert" >nul && echo   NEXTDOSVault\redalert from the testdata on D:
		)
		rem (System Shock's demo, on his card from 0.82 and 0.83, makes way for the full game)
		if exist "..\..\testdata\systemshock\data\citalog.res" if not exist "%%L:\NEXTDOSVault\systemshock\data\citalog.res" (
			xcopy /e /i /q /y "..\..\testdata\systemshock" "%%L:\NEXTDOSVault\systemshock" >nul && echo   NEXTDOSVault\systemshock: the full game from testdata
		)
	)
) )
if not defined FOUND echo No Next SD card found: copy vivado\build\nextdosvault.bit to \machines\NEXTDOSVault\core3.bit by hand.
echo.
if defined FAILED ( echo FAILED:!FAILED!  -- tell Claude, and send vivado\build\ reports if asked ) else echo Build OK: !REL!
pause
