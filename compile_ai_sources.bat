@echo off
rem Compile the bundled AI sources and put the behaviours where the
rem engine will load them.
rem
rem   compile_ai_sources.bat                 everything
rem   compile_ai_sources.bat 5E0063B4 ...    only these keys
rem   compile_ai_sources.bat --verify        also check each .ofc's hash
rem
rem The sources live in data\bge_ai_sourcecode_full: a .fct per
rem behaviour, a .var per variable table, the key table, and
rem behaviours.txt saying which model each behaviour's names resolve
rem against.
rem
rem Both kinds are compiled. Only the .ofc are copied into data\, which
rem is the folder the engine reads a key's file from instead of the big
rem file; the .ova stay in the build directory, since nothing is
rem replacing a variable table by default. Move one in by hand to do
rem that.
rem
rem It is a process per file and there are 12,537 of them, so this takes
rem a while. The progress line says where it is.

setlocal enabledelayedexpansion

set "HERE=%~dp0"
if "%HERE:~-1%"=="\" set "HERE=%HERE:~0,-1%"
set "SRC=%HERE%\data\bge_ai_sourcecode_full"
set "BUILD=%HERE%\build-ai"
set "DEST=%HERE%\data"
set "VERIFY=0"
set "ONLY="

:args
if "%~1"=="" goto argsdone
if /i "%~1"=="--verify" (
    set "VERIFY=1"
) else if /i "%~1"=="--help" (
    goto showhelp
) else if /i "%~1"=="-h" (
    goto showhelp
) else (
    set "first=%~1"
    if "!first:~0,1!"=="-" (
        echo unknown option: %~1 1>&2
        exit /b 2
    )
    set "ONLY=!ONLY! %~1"
)
shift
goto args
:argsdone

rem The compiler: beside the exe in an install, or a dotnet build in a
rem source tree. Nothing is searched for beyond these two.
set "AIC="
if exist "%HERE%\tools\irisEngAiCompiler.exe" set "AIC=%HERE%\tools\irisEngAiCompiler.exe"
if not defined AIC if exist "%HERE%\tools\irisEngAiCompiler" set "AIC=%HERE%\tools\irisEngAiCompiler"
if not defined AIC (
    where dotnet >nul 2>&1
    if errorlevel 1 (
        echo cannot find irisEngAiCompiler, and no dotnet to build it 1>&2
        echo expected %HERE%\tools\irisEngAiCompiler.exe 1>&2
        exit /b 1
    )
    if not exist "%HERE%\tools\AiCompiler\BgeAi.Cli\BgeAi.Cli.csproj" (
        echo cannot find irisEngAiCompiler, and no project to build it 1>&2
        exit /b 1
    )
    echo no built compiler beside the exe; building it with dotnet
    dotnet build -v q --nologo "%HERE%\tools\AiCompiler\BgeAi.Cli\BgeAi.Cli.csproj"
    if errorlevel 1 exit /b 1
    for /f "delims=" %%f in ('dir /b /s "%HERE%\tools\AiCompiler\BgeAi.Cli\irisEngAiCompiler.exe" 2^>nul') do set "AIC=%%f"
    if not defined AIC (
        for /f "delims=" %%f in ('dir /b /s "%HERE%\tools\AiCompiler\BgeAi.Cli\BgeAi.Cli.exe" 2^>nul') do set "AIC=%%f"
    )
)
if not defined AIC (
    echo cannot find the built compiler 1>&2
    exit /b 1
)

if not exist "%SRC%\fct" (
    echo no sources at %SRC% 1>&2
    exit /b 1
)

if not exist "%BUILD%\ova" mkdir "%BUILD%\ova"
if not exist "%BUILD%\ofc" mkdir "%BUILD%\ofc"
if not exist "%DEST%" mkdir "%DEST%"

set "IRISENG_AI_VARS=%SRC%\var"
set "IRISENG_AI_KEYS=%SRC%\keys.tsv"

rem ------------------------------------------------------------- vars

set "VARSBAD=0"
set "VARSBUILT=0"
if defined ONLY (
    echo only the named keys, so the variable tables are left alone
    goto behaviours
)

set /a total=0
for %%f in ("%SRC%\var\*.var") do set /a total+=1
echo compiling !total! variable tables
set /a n=0
for %%f in ("%SRC%\var\*.var") do (
    set "key=%%~nf"
    if /i "!key:~0,2!"=="0x" set "key=!key:~2!"
    "%AIC%" var "%%f" "%BUILD%\ova\!key!.ova" >nul 2>&1
    if errorlevel 1 (
        set /a VARSBAD+=1
        echo   FAILED !key!
    ) else (
        set /a VARSBUILT+=1
    )
    set /a n+=1
    set /a "tick=!n! %% 100"
    if !tick!==0 (
        set /a "pct=!n! * 100 / !total!"
        echo   !n!/!total!  ^(!pct!%%^)  !VARSBAD! failed
    )
)
echo   !n!/!total!  ^(100%%^)  !VARSBAD! failed

rem ------------------------------------------------------ behaviours
:behaviours

rem One `func` invocation per behaviour, with the model and the
rem reference map that behaviour needs. behaviours.txt is that table,
rem one row per behaviour and four `;`-separated fields:
rem
rem   KEY;source.fct;sha256;--model 0x... --ref 0x...=0x... ...
rem
set "PLAN=%BUILD%\plan.txt"
if exist "%PLAN%" del "%PLAN%"

if defined ONLY (
    rem A key that names nothing is a typo, and compiling the rest
    rem without saying so is how someone ends up believing a behaviour
    rem was rebuilt.
    for %%k in (!ONLY!) do (
        set "want=%%k"
        if /i "!want:~0,2!"=="0x" set "want=!want:~2!"
        set "found="
        for /f "usebackq delims=" %%r in (`findstr /b /i "!want!;" "%SRC%\behaviours.txt"`) do (
            echo %%r>>"%PLAN%"
            set "found=1"
        )
        if not defined found echo no behaviour with key !want! 1>&2
    )
) else (
    copy /y "%SRC%\behaviours.txt" "%PLAN%" >nul
)

if not exist "%PLAN%" (
    echo no behaviours selected 1>&2
    exit /b 1
)
set /a total=0
for /f "usebackq delims=" %%r in ("%PLAN%") do set /a total+=1
if !total!==0 (
    echo no behaviours selected 1>&2
    exit /b 1
)
if !total!==1 (echo compiling 1 behaviour) else (echo compiling !total! behaviours)

set "BUILTLIST=%BUILD%\built.txt"
if exist "%BUILTLIST%" del "%BUILTLIST%"
set /a n=0
set /a bad=0
set /a wrong=0
for /f "usebackq tokens=1,2,3,* delims=;" %%a in ("%PLAN%") do (
    "%AIC%" func "%SRC%\fct\%%b" "%BUILD%\ofc\%%a.ofc" %%d >nul 2>&1
    if errorlevel 1 (
        set /a bad+=1
        echo   FAILED %%a  ^(%%b^)
    ) else (
        echo %%a>>"%BUILTLIST%"
        if "!VERIFY!"=="1" call :checkhash "%BUILD%\ofc\%%a.ofc" "%%c" "%%a"
    )
    set /a n+=1
    set /a "tick=!n! %% 100"
    if !tick!==0 (
        set /a "pct=!n! * 100 / !total!"
        echo   !n!/!total!  ^(!pct!%%^)  !bad! failed
    )
)
echo   !n!/!total!  ^(100%%^)  !bad! failed

rem --------------------------------------------- only the .ofc go out

rem Only what this run built, so a selective run does not quietly push
rem out whatever an earlier one left in the build directory.
set /a copied=0
if exist "%BUILTLIST%" (
    for /f "usebackq delims=" %%k in ("%BUILTLIST%") do (
        if exist "%BUILD%\ofc\%%k.ofc" (
            copy /y "%BUILD%\ofc\%%k.ofc" "%DEST%\" >nul
            if not errorlevel 1 set /a copied+=1
        )
    )
)

echo.
if not defined ONLY echo variable tables : !VARSBUILT! built, !VARSBAD! failed ^(kept in build-ai\ova^)
set /a ok=!total!-!bad!
echo behaviours      : !ok! built, !bad! failed
if "!VERIFY!"=="1" echo hash mismatches : !wrong!
echo copied to data\ : !copied! .ofc
echo.
echo data\ is where the engine looks for a key's file instead of the big
echo file, so those behaviours now run from these sources. Delete them
echo from data\ to go back to the archive's own.

if not !bad!==0 exit /b 1
if not !VARSBAD!==0 exit /b 1
if not !wrong!==0 exit /b 1
exit /b 0

rem certutil rather than a hash tool that may not be there; its second
rem line is the digest, with spaces in older builds.
:checkhash
set "want=%~2"
set "got="
for /f "skip=1 delims=" %%h in ('certutil -hashfile "%~1" SHA256 2^>nul') do (
    if not defined got set "got=%%h"
)
set "got=%got: =%"
if /i not "%got%"=="%want%" (
    set /a wrong+=1
    echo   HASH  %~3
)
exit /b 0

:showhelp
for /f "tokens=1,* delims=:" %%a in ('findstr /n "^rem" "%~f0"') do (
    if %%a leq 21 echo %%b
)
exit /b 0
