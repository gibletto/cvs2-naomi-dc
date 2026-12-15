@echo off
setlocal
pushd "%~dp0"
rem Capcom vs. SNK 2 (NAOMI GD-ROM) - the game image, SNKGD_SL.BIN decrypted (same steps as the
rem Makefile). Set SHC to the bin folder of Hitachi SHC 5.1 Release 08, SHC_5_1R01 to Release 01's
rem (and for dc SHC_5_0R28 to SHC 5.0 Release 28's) and SDK_LIBS to the SDK's library folders
rem (README.md), and put your disc and its PIC in rom\ (or the folder ROM_DIR names).
rem build.bat dc builds the Dreamcast program, build\1ST_READ.BIN.
if "%SHC%"=="" echo set SHC to the folder of SHC 5.1 Release 08& goto fail
if "%SDK_LIBS%"=="" echo set SDK_LIBS to the SDK library folders, separated by ;& goto fail
if "%PYTHON%"=="" set PYTHON=python
if "%ROM_DIR%"=="" set ROM_DIR=rom
if /i "%~1"=="dc" goto dc
rem the arcade's, or with us the US disc's: Capcom's modules with TARGET_US, in build\obj\us
set US=
if /i "%~1"=="us" set US=--us
set DATA=build\link\data_800000.bin
if defined US set DATA=build\linkus\data_800000.bin
rem what the source does not have, taken from your disc (tools\cvs2rom.py): the game's files (the
rem pictures, the sound and the stages, image 0x800000 to 0x93DB8C0), and the program Sega's library
rem sends to the I/O controller
set FROMDISC=
if not exist %DATA% set FROMDISC=1
if not exist build\orig\nla6149.h set FROMDISC=1
if defined FROMDISC %PYTHON% tools\cvs2rom.py %US% %ROM_DIR% build || goto fail
set SHC_LIB=%SHC%
set SHC_TMP=build\tmp
rem Capcom's compiler options
set COPTS=-cpu=sh4 -endian=little -fpu=single -round=nearest -macsave=0 -pic=0 -optimize=1 -size -string=const -extra=a=400 -define=_STRICT_UNION_,__DEV_TYPE_DC__
set TCOPTS=%COPTS%
set AOPTS=-cpu=sh4 -endian=little
set OBJ=build\obj
set TOBJ=build\obj\test
set COBJ=build\obj
set CAOPTS=%AOPTS%
set MAIN=cvs2
set OUT=build
set SHA1=27186663ebae9e8c7206327ba012296b63c29568
set MAIN_SHA1=c3a46a43f54d3002ffd1cf7b33774e874d90d1fb
set TEST_SHA1=a12c0ea32ef417ed241ae96e3a903014ad43df05
set WHOSE=arcade's
if defined US (
	set COBJ=build\obj\us
	set CAOPTS=%AOPTS% -define=TARGET_US=1
	set MAIN=cvs2us
	set OUT=build\us
	set SHA1=1258fc29838da2b7d1202474df2e71be9615350f
	set MAIN_SHA1=8d14c4f59472643b65b5d519a8efee73e2e5c0e2
	set WHOSE=US disc's
)
if defined US set COPTS=%COPTS%,TARGET_US
rem set CHEATS=1 first: infinite vitality and gauge, endless clock (src\s_play.c); no longer matches the shipped bytes
if defined CHEATS set COPTS=%COPTS%,CVS2_CHEATS
set SUBS=%MAIN%.sub cvs2test.sub
for %%d in (%OBJ% %TOBJ% %COBJ% %OUT% build\tmp) do if not exist %%d mkdir %%d

echo compiling
for %%f in (src\*.c) do (
	"%SHC%\shc.exe" %%f %COPTS% -include=include -object=%COBJ%\%%~nf.obj >%OBJ%\shc.log 2>&1 || (type %OBJ%\shc.log & goto fail)
	findstr /c:") : " %OBJ%\shc.log
)
for %%f in (src\*.src) do (
	"%SHC%\asmsh.exe" %%f -object=%COBJ%\%%~nf.obj %CAOPTS% >%OBJ%\asm.log || (type %OBJ%\asm.log & goto fail)
)
rem Sega's modules: each library's options are in src\lib\LIBRARY\options (a module's own in
rem MODULE.options)
for /d %%d in (src\lib\*) do (
	for %%f in (%%d\*.c) do call :libc %%d %%f || goto fail
	for %%f in (%%d\*.src) do (
		"%SHC%\asmsh.exe" %%f -object=%OBJ%\%%~nf.obj %AOPTS% >%OBJ%\asm.log || (type %OBJ%\asm.log & goto fail)
	)
)
rem the test program's own modules; the rest of it is main's start-up and Sega's (the arcade's, on
rem the US disc too)
if defined US (
	"%SHC%\asmsh.exe" src\strt1.src -object=%OBJ%\strt1.obj %AOPTS% >%OBJ%\asm.log || (type %OBJ%\asm.log & goto fail)
)
for %%f in (src\test\*.c) do (
	"%SHC%\shc.exe" %%f %TCOPTS% -include=src\test,include -object=%TOBJ%\%%~nf.obj >%OBJ%\shc.log 2>&1 || (type %OBJ%\shc.log & goto fail)
	findstr /c:") : " %OBJ%\shc.log
)
for %%f in (src\test\*.src) do (
	"%SHC%\asmsh.exe" %%f -object=%TOBJ%\%%~nf.obj %AOPTS% >%OBJ%\asm.log || (type %OBJ%\asm.log & goto fail)
)
if exist %OBJ%\shc.log del %OBJ%\shc.log
if exist %OBJ%\asm.log del %OBJ%\asm.log

echo the fighters' data
rem the fighters' data (data\*.c): each file is a part of a fighter's pack, linked alone at 0 (its
rem tables hold offsets from its own start); tools\chrpack.py packs them as the image has them
set DATAOUT=build\data
if defined US set DATAOUT=build\data\us
if not exist %DATAOUT% mkdir %DATAOUT%
for %%f in (data\*.c) do call :data %%~nf || goto fail
%PYTHON% tools\chrpack.py %DATAOUT% %OUT%\chardata.bin || goto fail

echo copying the libraries
rem build\sdk\N has those the links take from the Nth folder of SDK_LIBS
set N=0
for %%d in ("%SDK_LIBS:;=" "%") do call :sdk "%%~d" || goto fail

echo linking
"%SHC%\lnk.exe" -subcommand=%MAIN%.sub >build\lnk.log || (findstr /b /c:"**" build\lnk.log & goto fail)
"%SHC%\lnk.exe" -subcommand=cvs2test.sub >build\lnktest.log || (findstr /b /c:"**" build\lnktest.log & goto fail)
for %%f in (%MAIN% cvs2test fill tail gap end) do if exist build\%%f.bin del build\%%f.bin
rem the head and the main program from 0C020000 (image 0), and the test program from 0C020000
rem (image 0x200000), to the end of their data: between sections the fill is elf2bin's 0xFF
pushd build
"%SHC%\elf2bin.exe" -b ff -s 0C020000 %MAIN%.abs %MAIN%.bin >%MAIN%.log 2>&1
"%SHC%\elf2bin.exe" -b ff -s 0C020000 cvs2test.abs cvs2test.bin >cvs2test.log 2>&1
popd

rem the 0xFF after the main program (up to 0x200000), after the test program (to 0x240000), after
rem the fighters' data (0x310000 to 0x800000) and after the game's files (0x93DB8C0 to the image's
rem end, 0x9800000) are cut to length from a link of nothing else
>build\fill.src echo           .SECTION  FILL,DATA,ALIGN=4
echo           .DATAB.B  H'500000,H'FF>>build\fill.src
echo           .END>>build\fill.src
echo input build\fill.obj>build\fill.sub
echo output build\fill.abs>>build\fill.sub
echo elf>>build\fill.sub
echo form a>>build\fill.sub
echo start FILL(0)>>build\fill.sub
echo exit>>build\fill.sub
"%SHC%\asmsh.exe" build\fill.src -object=build\fill.obj %AOPTS% >build\fill.log || goto fail
"%SHC%\lnk.exe" -subcommand=build\fill.sub >>build\fill.log || goto fail
for %%f in (build\%MAIN%.bin) do set /a PAD=0x200000-%%~zf
rem the length in hexadecimal
%ComSpec% /c exit %PAD%
"%SHC%\elf2bin.exe" -s 0 -e %=ExitCode% build\fill.abs build\fill.bin >>build\fill.log 2>&1
for %%f in (build\cvs2test.bin) do set /a PAD=0x40000-%%~zf
%ComSpec% /c exit %PAD%
"%SHC%\elf2bin.exe" -s 0 -e %=ExitCode% build\fill.abs build\tail.bin >>build\fill.log 2>&1
"%SHC%\elf2bin.exe" -s 0 -e 4F0000 build\fill.abs build\gap.bin >>build\fill.log 2>&1
"%SHC%\elf2bin.exe" -s 0 -e 424740 build\fill.abs build\end.bin >>build\fill.log 2>&1

rem SNKGD_SL.BIN: the head and the main program, 0xFF up to 0x200000 (the main program's load is
rem 0x200000 bytes from 0x1000, so its last 0x1000 are the test program's first), the test program
rem and 0xFF to 0x240000, the fighters' data (from data\), 0xFF to 0x800000, the game's files (cut
rem from your image) and 0xFF to the end
copy /b build\%MAIN%.bin+build\fill.bin+build\cvs2test.bin+build\tail.bin+%OUT%\chardata.bin+build\gap.bin+%DATA%+build\end.bin %OUT%\SNKGD_SL.BIN >nul
rem the two programs and the image are checked, and the image is encrypted again with the PIC's
rem key, which gives SNKGD_SL.BIN as the GD-ROM has it (tools\cvs2rom.py checks it)
call :check build\%MAIN%.bin %MAIN_SHA1% "the %WHOSE% head and main program" || goto fail
call :check build\cvs2test.bin %TEST_SHA1% "the arcade's test program" || goto fail
call :check %OUT%\SNKGD_SL.BIN %SHA1% "the %WHOSE%" || goto fail
%PYTHON% tools\cvs2rom.py %US% --encrypt %ROM_DIR% %OUT%\SNKGD_SL.BIN %OUT%\gdrom\SNKGD_SL.BIN || goto fail
popd
exit /b 0

:dc
rem The Dreamcast program, 1ST_READ.BIN of the Japanese disc (build.bat dc). SDK_LIBS has five more
rem folders (README.md). Each object that cvs2dc.sub links is compiled from the first of src\dc,
rem src, src\dc\lib and src\lib that has it: Capcom's with TARGET_DC defined, Sega's (and the
rem start-up's, which has its own options) with theirs.
set SHC_LIB=%SHC%
set SHC_TMP=build\tmp
set COPTS=-cpu=sh4 -endian=little -fpu=single -round=nearest -macsave=0 -pic=0 -optimize=1 -size -string=const -extra=a=400 -define=_STRICT_UNION_,__DEV_TYPE_DC__,TARGET_DC
if defined CHEATS set COPTS=%COPTS%,CVS2_CHEATS
set AOPTS=-cpu=sh4 -endian=little
set SUBS=cvs2dc.sub
set SHA1=9ffd21399fdf3dfcdacaddfc1bb6e0dc9cfc28a8
for %%d in (build\obj\dc build\tmp) do if not exist %%d mkdir %%d
echo compiling
for /f "tokens=2" %%i in ('findstr /b /c:"input build\obj\dc" %SUBS%') do call :dcobj %%~ni || goto fail
del build\obj\dc\shc.log build\obj\dc\asm.log 2>nul
echo copying the libraries
set N=0
for %%d in ("%SDK_LIBS:;=" "%") do call :sdk "%%~d" || goto fail
echo linking
"%SHC%\lnk.exe" -subcommand=%SUBS% >build\lnkdc.log || (findstr /b /c:"**" build\lnkdc.log & goto fail)
if exist build\1ST_READ.BIN del build\1ST_READ.BIN
rem from 8C010000 to the end of DSG; the Dreamcast's gaps are 0
pushd build
"%SHC%\elf2bin.exe" -b 00 -s 8C010000 cvs2dc.abs 1ST_READ.BIN >cvs2dc.log 2>&1
popd
call :check build\1ST_READ.BIN %SHA1% "the disc's" || goto fail
popd
exit /b 0

:check
rem %1 is %3 if its SHA-1 is %2
certutil -hashfile %1 SHA1 | findstr /i /c:"%2" >nul || (echo %1 is not %~3& exit /b 1)
echo %1 is %~3: SHA-1 %2
exit /b 0

:dcobj
rem compile build\obj\dc\%1.obj from the first source that has it; LIBRARY_NAME is a library's
rem module with the name of one of Capcom's
set DCOBJ=%1
for %%d in (src\dc src) do for %%f in (%%d\%1.c %%d\%1.src) do if exist %%f (call :dcone %%f %%d & exit /b)
for %%l in (src\dc\lib src\lib) do for /d %%d in (%%l\*) do for %%f in (%%d\%1.c %%d\%1.cpp %%d\%1.src) do if exist %%f (call :dcone %%f %%d & exit /b)
for /f "tokens=1* delims=_" %%a in ("%1") do for %%l in (src\dc\lib src\lib) do if exist %%l\%%a\%%b.c (call :dcone %%l\%%a\%%b.c %%l\%%a & exit /b)
echo no source for build\obj\dc\%1.obj
exit /b 1
:dcone
if /i "%~x1"==".src" (
	"%SHC%\asmsh.exe" %1 -object=build\obj\dc\%DCOBJ%.obj %AOPTS% >build\obj\dc\asm.log || (type build\obj\dc\asm.log & exit /b 1)
	exit /b 0
)
set LIB=%2
for %%l in ("%LIB%") do set LIBNAME=%%~nxl
for %%l in ("%LIB%\..") do set LIBDIR=%%~nxl
if exist %~dpn1.options goto dclib
if /i "%LIBDIR%"=="lib" goto dclib
set INC=include,src\dc
if /i "%LIBNAME%"=="dc" set INC=src\dc,include
"%SHC%\shc.exe" %1 %COPTS% -include=%INC% -object=build\obj\dc\%DCOBJ%.obj >build\obj\dc\shc.log 2>&1 || (type build\obj\dc\shc.log & exit /b 1)
findstr /c:") : " build\obj\dc\shc.log
exit /b 0
:dclib
rem Sega's (and the start-up's): the module's options, its folder's, or else its library's in src\lib;
rem one with inline assembler is compiled to assembler source and assembled
set OPTS=src\lib\%LIBNAME%\options
if exist %LIB%\options set OPTS=%LIB%\options
if exist %~dpn1.options set OPTS=%~dpn1.options
set /p OPTS=<%OPTS%
call :release %LIB% || exit /b 1
findstr /c:"#pragma inline_asm" %1 >nul && goto dclibasm
if /i "%~x1"==".cpp" goto dccpp
"%CC%\shc.exe" %1 %OPTS% -include=%LIB%,include -object=build\obj\dc\%DCOBJ%.obj >build\obj\dc\shc.log 2>&1 || (type build\obj\dc\shc.log & exit /b 1)
findstr /c:") : " build\obj\dc\shc.log
set SHC_LIB=%SHC%
exit /b 0
:dccpp
rem a C++ module (Sega's modem library), by the release's shcpp.exe: its command line is too short
rem for the options, so they go in a subcommand file
>build\tmp\%DCOBJ%.sub echo %OPTS% -include=%LIB%,include -object=build\obj\dc\%DCOBJ%.obj
set SHCPP_LIB=%CC%
set SHCPP_TMP=%SHC_TMP%
"%CC%\shcpp.exe" %1 -subcommand=build\tmp\%DCOBJ%.sub >build\obj\dc\shc.log 2>&1 || (type build\obj\dc\shc.log & exit /b 1)
findstr /c:") : " build\obj\dc\shc.log
del build\tmp\%DCOBJ%.sub
set SHC_LIB=%SHC%
exit /b 0
:dclibasm
"%CC%\shc.exe" %1 %OPTS% -code=asmcode -include=%LIB%,include -object=build\tmp\%DCOBJ%.src >build\obj\dc\shc.log 2>&1 || (type build\obj\dc\shc.log & exit /b 1)
"%CC%\asmsh.exe" build\tmp\%DCOBJ%.src -object=build\obj\dc\%DCOBJ%.obj %AOPTS% >build\obj\dc\asm.log || (type build\obj\dc\asm.log & exit /b 1)
set SHC_LIB=%SHC%
exit /b 0

:data
rem compile data\%1.c, link it at 0 and convert it to %DATAOUT%\%1.bin
"%SHC%\shc.exe" data\%1.c %COPTS% -include=include -object=%DATAOUT%\%1.obj >%DATAOUT%\shc.log 2>&1 || (type %DATAOUT%\shc.log & exit /b 1)
findstr /c:") : " %DATAOUT%\shc.log
echo input %DATAOUT%\%1.obj>%DATAOUT%\link.sub
echo output %DATAOUT%\%1.abs>>%DATAOUT%\link.sub
echo elf>>%DATAOUT%\link.sub
echo form a>>%DATAOUT%\link.sub
echo start C(0)>>%DATAOUT%\link.sub
echo exit>>%DATAOUT%\link.sub
"%SHC%\lnk.exe" -subcommand=%DATAOUT%\link.sub >%DATAOUT%\lnk.log || (type %DATAOUT%\lnk.log & exit /b 1)
if exist %DATAOUT%\%1.bin del %DATAOUT%\%1.bin
"%SHC%\elf2bin.exe" %DATAOUT%\%1.abs %DATAOUT%\%1.bin >%DATAOUT%\lnk.log 2>&1 || exit /b 1
exit /b 0

:sdk
rem copy the libraries that the links take from %1, the next folder of SDK_LIBS
set /a N+=1
if not exist build\sdk\%N% mkdir build\sdk\%N%
for /f "tokens=4,5 delims=\( " %%a in ('findstr /c:"input build\sdk" %SUBS%') do (
	if "%%a"=="%N%" if not exist build\sdk\%N%\%%b copy /y "%~1\%%b" build\sdk\%N% >nul || exit /b 1
)
exit /b 0

:libc
rem compile %2, a module of the library in %1; one with inline assembler is compiled to assembler
rem source and assembled, as Sega's makefiles did
set OPTS=%1\options
if exist %~dpn2.options set OPTS=%~dpn2.options
set /p OPTS=<%OPTS%
call :release %1 || exit /b 1
findstr /c:"#pragma inline_asm" %2 >nul && goto libasm
"%CC%\shc.exe" %2 %OPTS% -include=%1,include,build\orig -object=%OBJ%\%~n2.obj >%OBJ%\shc.log 2>&1 || (type %OBJ%\shc.log & exit /b 1)
findstr /c:") : " %OBJ%\shc.log
set SHC_LIB=%SHC%
exit /b 0
:libasm
"%CC%\shc.exe" %2 %OPTS% -code=asmcode -include=%1,include,build\orig -object=build\tmp\%~n2.src >%OBJ%\shc.log 2>&1 || (type %OBJ%\shc.log & exit /b 1)
"%CC%\asmsh.exe" build\tmp\%~n2.src -object=%OBJ%\%~n2.obj %AOPTS% >%OBJ%\asm.log || (type %OBJ%\asm.log & exit /b 1)
set SHC_LIB=%SHC%
exit /b 0

:release
rem the compiler for a library in folder %1: SHC unless the folder's file shc names an older release
rem that built it (5.1r01: the one in SHC_5_1R01), as tools/shc.py does
set CC=%SHC%
if not exist %1\shc exit /b 0
set /p REL=<%1\shc
if not defined SHC_%REL:.=_% echo set SHC_%REL:.=_% to the folder of SHC %REL%& exit /b 1
call set CC=%%SHC_%REL:.=_%%%
set SHC_LIB=%CC%
exit /b 0

:fail
popd
exit /b 1
