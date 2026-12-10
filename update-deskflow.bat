<# : update-deskflow.bat - batch part (PowerShell sees this block as a comment)
@echo off
setlocal
rem ---------------------------------------------------------------
rem Pobiera najnowsza paczke deskflow-dual z prywatnego repo
rem Fusik/deskflow-dual (GitHub Releases) i instaluje ja do folderu.
rem Folder "settings" (konfiguracja, TLS) nie jest nadpisywany.
rem
rem Logowanie do GitHuba jak w BimViewer: przez Git (Git Credential
rem Manager). Przy pierwszym uruchomieniu Git otworzy logowanie
rem w przegladarce. Brak Git - skrypt zainstaluje go przez winget.
rem
rem Uzycie: update-deskflow.bat [folder_instalacji]
rem   domyslnie: folder "Deskflow" obok tego pliku
rem Log: update-deskflow.log obok tego pliku
rem ---------------------------------------------------------------
set "DF_SELF=%~f0"
set "DF_HERE=%~dp0"
set "DF_TARGET=%~1"
powershell -NoProfile -ExecutionPolicy Bypass -Command "Invoke-Expression ([IO.File]::ReadAllText($env:DF_SELF))"
set "RC=%errorlevel%"
echo.
pause
exit /b %RC%
#>

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$repo = 'Fusik/deskflow-dual'
$assetName = 'deskflow-dual.zip'
$userAgent = 'deskflow-dual-updater'
$here = $env:DF_HERE
$target = if ($env:DF_TARGET) { $env:DF_TARGET } else { Join-Path $here 'Deskflow' }
$target = [IO.Path]::GetFullPath($target)
$log = Join-Path $here 'update-deskflow.log'
$work = Join-Path $env:TEMP 'deskflow-dual-update'

function Say([string]$text) {
  Write-Host $text
  Add-Content -LiteralPath $log -Value $text
}

function Invoke-GitCredential([string]$action, [string]$text) {
  # git needs LF line endings and no byte order mark; .NET adds a BOM to redirected stdin
  # when the console uses UTF-8, so the request goes through a file and cmd redirection
  $request = Join-Path $env:TEMP ("deskflow-cred-{0}.txt" -f [guid]::NewGuid())
  try {
    [IO.File]::WriteAllText($request, $text.Replace("`r`n", "`n"), (New-Object Text.UTF8Encoding $false))
    $output = cmd /c "git credential $action < `"$request`""
    return ($output -join "`n")
  } finally {
    Remove-Item -LiteralPath $request -Force -ErrorAction SilentlyContinue
  }
}

Set-Content -LiteralPath $log -Value ("[{0}] start" -f (Get-Date -Format s))
try {
  Say "Folder instalacji: $target"

  if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    Say 'Brak Git - instaluje przez winget (logowanie do GitHuba obsluguje Git Credential Manager)...'
    winget install --id Git.Git -e --accept-source-agreements --accept-package-agreements
    Say 'Git zainstalowany. Zamknij to okno i uruchom skrypt ponownie.'
    exit 0
  }

  # same login as "git clone" of private repos (e.g. BimViewer); the first time Git asks in the browser
  $credential = Invoke-GitCredential 'fill' "protocol=https`nhost=github.com`n`n"
  $tokenLine = ($credential -split "`n") | Where-Object { $_ -like 'password=*' } | Select-Object -First 1
  if (-not $tokenLine) { throw 'Brak logowania do GitHuba. Uruchom skrypt ponownie i zaloguj sie w oknie Git.' }
  $token = $tokenLine.Substring(9).Trim()
  $headers = @{ Authorization = "Bearer $token"; 'X-GitHub-Api-Version' = '2022-11-28' }

  # Windows PowerShell 5.1 returns a JSON array as one object, so index it without @()
  $releases = Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/releases?per_page=100" -Headers $headers -UserAgent $userAgent
  # login worked: let Git keep it for the next run
  Invoke-GitCredential 'approve' $credential | Out-Null
  if (-not $releases) { throw "Brak release w $repo." }
  # GitHub orders by tag text (dual.9 before dual.14), so take the newest by publish date
  $release = $releases | Sort-Object { [datetime]$_.published_at } -Descending | Select-Object -First 1
  $asset = $release.assets | Where-Object { $_.name -eq $assetName } | Select-Object -First 1
  if (-not $asset) { throw "Release $($release.tag_name) nie ma pliku $assetName." }
  Say "Wersja: $($release.tag_name)"

  if (Test-Path $work) { Remove-Item -Recurse -Force $work }
  New-Item -ItemType Directory -Force $work | Out-Null
  $zip = Join-Path $work $assetName
  Say "Pobieram $assetName ($([math]::Round($asset.size / 1MB, 1)) MB)..."
  # GitHub redirects the asset to storage that must be called without the token
  $request = [Net.HttpWebRequest]::Create($asset.url)
  $request.AllowAutoRedirect = $false
  $request.UserAgent = $userAgent
  $request.Accept = 'application/octet-stream'
  $request.Headers.Add('Authorization', "Bearer $token")
  $response = $request.GetResponse()
  $status = [int]$response.StatusCode
  if ($status -ge 300 -and $status -lt 400) {
    $location = $response.Headers['Location']
    $response.Close()
    (New-Object Net.WebClient).DownloadFile($location, $zip)
  } else {
    $file = [IO.File]::Create($zip)
    try { $response.GetResponseStream().CopyTo($file) } finally { $file.Close(); $response.Close() }
  }
  if (-not (Test-Path $zip)) { throw 'Pobieranie nie powiodlo sie.' }

  Say 'Zamykam Deskflow uruchomiony z folderu instalacji...'
  Get-Process deskflow* -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith($target, [StringComparison]::OrdinalIgnoreCase) } |
    Stop-Process -Force
  Start-Sleep -Seconds 1

  Say 'Rozpakowuje...'
  $unpacked = Join-Path $work 'unpacked'
  Expand-Archive -LiteralPath $zip -DestinationPath $unpacked -Force
  # everything except the settings folder; robocopy returns 8 or more on errors
  & robocopy $unpacked $target /E /XD settings /NFL /NDL /NJH /NJS /NP | Out-Null
  if ($LASTEXITCODE -ge 8) { throw 'Kopiowanie nie powiodlo sie - czy Deskflow z tego folderu jest zamkniety?' }

  # first install: portable mode (settings next to the exe, no Windows service)
  $settings = Join-Path $target 'settings'
  if (-not (Test-Path $settings)) { New-Item -ItemType Directory -Force $settings | Out-Null }
  $conf = Join-Path $settings 'Deskflow.conf'
  if (-not (Test-Path $conf)) { New-Item -ItemType File $conf | Out-Null }

  Remove-Item -Recurse -Force $work
  Say "Zainstalowano $($release.tag_name) w $target"
  # an antivirus may still be scanning the fresh exe ("Access is denied"): try again a few times
  $exe = Join-Path $target 'deskflow.exe'
  for ($attempt = 1; $attempt -le 5; $attempt++) {
    try {
      Start-Process $exe -ErrorAction Stop
      exit 0
    } catch {
      Add-Content -LiteralPath $log -Value ("start attempt {0}: {1}" -f $attempt, $_.Exception.Message)
      Start-Sleep -Seconds 2
    }
  }
  Say "Uruchom Deskflow recznie: $exe (Windows nie pozwolil uruchomic go ze skryptu)"
  exit 0
} catch {
  Say "[BLAD] $($_.Exception.Message)"
  Say "Szczegoly: $log"
  exit 1
}
