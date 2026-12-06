@echo off
rem Compile the bundled AI sources and put the behaviours where the
rem engine will load them.
rem
rem   compile_ai_sources.bat                 everything
rem   compile_ai_sources.bat 5E0063B4 ...    only these keys
rem   compile_ai_sources.bat --verify        also check each .ofc's hash
rem
rem Logs (same folder as this script, overwritten each run):
rem   compile_ai_sources.log      every compiler stdout/stderr
rem   compile_ai_failures.log     only failed compiles, with the reason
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
rem The compiler is started once (irisEngAiCompiler batch). A process
rem per file is the old, slow path.

setlocal enabledelayedexpansion

set "HERE=%~dp0"
if "%HERE:~-1%"=="\" set "HERE=%HERE:~0,-1%"
set "SRC=%HERE%\data\bge_ai_sourcecode_full"
set "BUILD=%HERE%\build-ai"
set "DEST=%HERE%\data"
set "LOG=%HERE%\compile_ai_sources.log"
set "FAILLOG=%HERE%\compile_ai_failures.log"
set "LASTLOG=%HERE%\compile_ai_last.txt"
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

call :log_begin

set "IRISENG_AI_VARS=%SRC%\var"
set "IRISENG_AI_KEYS=%SRC%\keys.tsv"

rem behaviours.txt: KEY;source.fct;sha256;--model ... --ref ...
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
        if not defined found echo [%DATE% %TIME%] no behaviour with key !want!>>"%LOG%"
        if not defined found echo [%DATE% %TIME%] no behaviour with key !want!>>"%FAILLOG%"
    )
) else (
    copy /y "%SRC%\behaviours.txt" "%PLAN%" >nul
)

if not exist "%PLAN%" (
    echo no behaviours selected 1>&2
    echo [%DATE% %TIME%] no behaviours selected>>"%LOG%"
    exit /b 1
)
set /a total=0
for /f "usebackq delims=" %%r in ("%PLAN%") do set /a total+=1
if !total!==0 (
    echo no behaviours selected 1>&2
    echo [%DATE% %TIME%] no behaviours selected>>"%LOG%"
    exit /b 1
)
set "BUILTLIST=%BUILD%\built.txt"
if exist "%BUILTLIST%" del "%BUILTLIST%"
set "SKIPVARS="
if defined ONLY set "SKIPVARS=--skip-vars"
set "VERIFYARG="
if "!VERIFY!"=="1" set "VERIFYARG=--verify"
>>"%LOG%" echo [%DATE% %TIME%] irisEngAiCompiler batch  !total! behaviour(s)
"%AIC%" batch --vars "%SRC%\var" --keys "%SRC%\keys.tsv" --var-out "%BUILD%\ova" --fct-dir "%SRC%\fct" --ofc-out "%BUILD%\ofc" --plan "%PLAN%" --log "%LOG%" --fail-log "%FAILLOG%" --built-list "%BUILTLIST%" --progress 100 !SKIPVARS! !VERIFYARG!
set "BATCHRC=!errorlevel!"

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
echo copied to data\ : !copied! .ofc
echo logs            : %LOG%
echo failures        : %FAILLOG%
echo.
echo data\ is where the engine looks for a key's file instead of the big
echo file, so those behaviours now run from these sources. Delete them
echo from data\ to go back to the archive's own.

>>"%LOG%" echo.
>>"%LOG%" echo [%DATE% %TIME%] done copied=!copied! batch_rc=!BATCHRC!
if exist "%LASTLOG%" del "%LASTLOG%"
if not "!BATCHRC!"=="0" exit /b 1
exit /b 0

:log_begin
rem Put >>file first. echo TEXT0>>file is parsed as redirect of handle 0.
> "%LOG%" echo compile_ai_sources log
>>"%LOG%" echo started %DATE% %TIME%
>>"%LOG%" echo HERE=%HERE%
>>"%LOG%" echo compiler=%AIC%
>>"%LOG%" echo SRC=%SRC%
>>"%LOG%" echo BUILD=%BUILD%
>>"%LOG%" echo DEST=%DEST%
>>"%LOG%" echo VERIFY=%VERIFY%
>>"%LOG%" echo ONLY=%ONLY%
>>"%LOG%" echo.
>>"%LOG%" echo FAST PATH: irisEngAiCompiler batch  (one process, many files)
>>"%LOG%" echo OK/FAIL lines and compiler errors are appended below.
>>"%LOG%" echo.
> "%FAILLOG%" echo compile_ai_sources failures
>>"%FAILLOG%" echo started %DATE% %TIME%
>>"%FAILLOG%" echo compiler=%AIC%
>>"%FAILLOG%" echo.
echo Logs will be written to:
echo   %LOG%
echo   %FAILLOG%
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
    >>"%LOG%" echo [%DATE% %TIME%] HASH mismatch %~3 want=%want% got=%got%
    >>"%FAILLOG%" echo [%DATE% %TIME%] HASH mismatch %~3 want=%want% got=%got%
)
exit /b 0

:showhelp
for /f "tokens=1,* delims=:" %%a in ('findstr /n "^rem" "%~f0"') do (
    if %%a leq 27 echo %%b
)
exit /b 0
