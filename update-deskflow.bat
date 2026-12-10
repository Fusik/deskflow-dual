@echo off
setlocal EnableExtensions
rem ---------------------------------------------------------------
rem Pobiera najnowsza paczke deskflow-dual z prywatnego repo
rem Fusik/deskflow-dual (GitHub Releases) i instaluje ja do folderu.
rem Folder "settings" (konfiguracja, TLS) nie jest nadpisywany.
rem
rem Wymaga: GitHub CLI (gh) zalogowanego na konto z dostepem do repo.
rem   winget install GitHub.cli
rem   gh auth login
rem
rem Uzycie: update-deskflow.bat [folder_instalacji]
rem   domyslnie: folder "Deskflow" obok tego pliku
rem ---------------------------------------------------------------

set "REPO=Fusik/deskflow-dual"
set "ASSET=deskflow-dual.zip"
set "TARGET=%~1"
if "%TARGET%"=="" set "TARGET=%~dp0Deskflow"
set "WORK=%TEMP%\deskflow-dual-update"

where gh >nul 2>nul
if errorlevel 1 (
  echo [BLAD] Brak GitHub CLI. Zainstaluj: winget install GitHub.cli, potem: gh auth login
  exit /b 1
)
gh auth status >nul 2>nul
if errorlevel 1 (
  echo [BLAD] gh nie jest zalogowany. Uruchom: gh auth login
  exit /b 1
)

set "TAG="
for /f "usebackq delims=" %%t in (`gh release list -R %REPO% --limit 1 --json tagName -q ".[0].tagName"`) do set "TAG=%%t"
if "%TAG%"=="" (
  echo [BLAD] Nie znaleziono zadnego release w %REPO%.
  exit /b 1
)
echo Wersja: %TAG%
echo Folder: %TARGET%

if exist "%WORK%" rmdir /s /q "%WORK%"
mkdir "%WORK%"
gh release download "%TAG%" -R %REPO% -p "%ASSET%" -D "%WORK%"
if errorlevel 1 (
  echo [BLAD] Pobieranie nie powiodlo sie.
  exit /b 1
)

echo Zamykam Deskflow uruchomiony z folderu instalacji...
powershell -NoProfile -Command "$t=[IO.Path]::GetFullPath('%TARGET%'); Get-Process deskflow* -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($t, [StringComparison]::OrdinalIgnoreCase) } | Stop-Process -Force; Start-Sleep -Seconds 1"

powershell -NoProfile -Command "Expand-Archive -LiteralPath '%WORK%\%ASSET%' -DestinationPath '%WORK%\unpacked' -Force"
if errorlevel 1 (
  echo [BLAD] Rozpakowanie nie powiodlo sie.
  exit /b 1
)

rem kopiuj wszystko poza folderem settings; robocopy zwraca kod >= 8 przy bledzie
robocopy "%WORK%\unpacked" "%TARGET%" /E /XD settings /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 (
  echo [BLAD] Kopiowanie plikow nie powiodlo sie.
  exit /b 1
)

rem pierwsza instalacja: tryb portable (ustawienia obok exe, bez uslugi Windows)
if not exist "%TARGET%\settings" mkdir "%TARGET%\settings"
if not exist "%TARGET%\settings\Deskflow.conf" type nul > "%TARGET%\settings\Deskflow.conf"

rmdir /s /q "%WORK%"
echo Zainstalowano %TAG% w %TARGET%
start "" "%TARGET%\deskflow.exe"
exit /b 0
