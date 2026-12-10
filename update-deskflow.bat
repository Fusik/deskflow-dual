@echo off
setlocal EnableExtensions
rem ---------------------------------------------------------------
rem Pobiera najnowsza paczke deskflow-dual z prywatnego repo
rem Fusik/deskflow-dual (GitHub Releases) i instaluje ja do folderu.
rem Folder "settings" (konfiguracja, TLS) nie jest nadpisywany.
rem
rem Wymaga: GitHub CLI (gh) zalogowanego na konto z dostepem do repo:
rem   winget install GitHub.cli
rem   gh auth login
rem
rem Uzycie: update-deskflow.bat [folder_instalacji]
rem   domyslnie: folder "Deskflow" obok tego pliku
rem Log: update-deskflow.log obok tego pliku
rem ---------------------------------------------------------------

set "REPO=Fusik/deskflow-dual"
set "ASSET=deskflow-dual.zip"
set "TARGET=%~1"
if "%TARGET%"=="" set "TARGET=%~dp0Deskflow"
set "WORK=%TEMP%\deskflow-dual-update"
set "LOG=%~dp0update-deskflow.log"

echo [%date% %time%] start > "%LOG%"
call :say Folder instalacji: %TARGET%

where gh >> "%LOG%" 2>&1
if errorlevel 1 goto no_gh
gh auth status >> "%LOG%" 2>&1
if errorlevel 1 goto no_auth

set "TAG="
for /f "usebackq delims=" %%t in (`gh api repos/%REPO%/releases --jq ".[0].tag_name" 2^>^> "%LOG%"`) do set "TAG=%%t"
if "%TAG%"=="" goto no_release
call :say Wersja: %TAG%

if exist "%WORK%" rmdir /s /q "%WORK%"
mkdir "%WORK%"
call :say Pobieram %ASSET%...
gh release download "%TAG%" -R %REPO% -p "%ASSET%" -D "%WORK%" >> "%LOG%" 2>&1
if errorlevel 1 goto download_failed
if not exist "%WORK%\%ASSET%" goto download_failed

call :say Zamykam Deskflow uruchomiony z folderu instalacji...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t=[IO.Path]::GetFullPath('%TARGET%'); Get-Process deskflow* -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($t, [StringComparison]::OrdinalIgnoreCase) } | Stop-Process -Force; Start-Sleep -Seconds 1" >> "%LOG%" 2>&1

call :say Rozpakowuje...
powershell -NoProfile -ExecutionPolicy Bypass -Command "Expand-Archive -LiteralPath '%WORK%\%ASSET%' -DestinationPath '%WORK%\unpacked' -Force" >> "%LOG%" 2>&1
if errorlevel 1 goto unpack_failed

rem kopiuj wszystko poza folderem settings; robocopy zwraca kod >= 8 przy bledzie
robocopy "%WORK%\unpacked" "%TARGET%" /E /XD settings /NFL /NDL /NJH /NJS /NP >> "%LOG%" 2>&1
if errorlevel 8 goto copy_failed

rem pierwsza instalacja: tryb portable (ustawienia obok exe, bez uslugi Windows)
if not exist "%TARGET%\settings" mkdir "%TARGET%\settings"
if not exist "%TARGET%\settings\Deskflow.conf" type nul > "%TARGET%\settings\Deskflow.conf"

rmdir /s /q "%WORK%"
call :say Zainstalowano %TAG% w %TARGET%
start "" "%TARGET%\deskflow.exe"
goto done

:no_gh
call :say [BLAD] Brak GitHub CLI. Zainstaluj: winget install GitHub.cli, potem: gh auth login
goto fail
:no_auth
call :say [BLAD] gh nie jest zalogowany. Uruchom: gh auth login
goto fail
:no_release
call :say [BLAD] Nie udalo sie odczytac wersji z %REPO%. Sprawdz dostep: gh repo view %REPO%
goto fail
:download_failed
call :say [BLAD] Pobieranie nie powiodlo sie. Szczegoly w %LOG%
goto fail
:unpack_failed
call :say [BLAD] Rozpakowanie nie powiodlo sie. Szczegoly w %LOG%
goto fail
:copy_failed
call :say [BLAD] Kopiowanie nie powiodlo sie - czy Deskflow z tego folderu jest zamkniety? Szczegoly w %LOG%
goto fail

:say
echo %*
echo %* >> "%LOG%"
exit /b 0

:fail
echo.
pause
exit /b 1

:done
echo.
pause
exit /b 0
