<#
.SYNOPSIS
  Installa "3dp" (servizio locale della stampante, senza Kafka) per l'utente corrente, senza diritti di amministratore.

.DESCRIPTION
  irm https://github.com/AEndrix03/3DP-Driver-Core/releases/latest/download/install.ps1 | iex
  .\install.ps1                  dal pacchetto estratto: installa quello, senza scaricare

  Con opzioni, da Internet:
  & ([scriptblock]::Create((irm https://github.com/AEndrix03/3DP-Driver-Core/releases/latest/download/install.ps1))) -Startup

  Copia il programma in %LOCALAPPDATA%\Programs\3dp, aggiunge il comando 3dp al PATH dell'utente e crea
  i collegamenti nel menu Start. I dati (storico, G-code, configurazione) stanno in %LOCALAPPDATA%\3dp.

.PARAMETER Version
  Una release precisa (es. v0.1.0) invece dell'ultima.
.PARAMETER Startup
  Avvia il servizio all'accesso a Windows (finestra ridotta a icona).
.PARAMETER Flash
  Alla fine carica il firmware sulla scheda collegata.
.PARAMETER Uninstall
  Toglie programma, collegamenti e voce del PATH. I dati in %LOCALAPPDATA%\3dp restano.
#>
param(
    [string]$Version = 'latest',
    [string]$Dir = (Join-Path $env:LOCALAPPDATA 'Programs\3dp'),
    [switch]$Startup,
    [switch]$Flash,
    [switch]$Uninstall
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue' # Invoke-WebRequest di PowerShell 5 e' lentissimo con la barra
$repo = 'AEndrix03/3DP-Driver-Core'
$exe = Join-Path $Dir 'bin\3dp.exe'
$bin = Join-Path $Dir 'bin'
$menu = Join-Path ([Environment]::GetFolderPath('Programs')) '3DP'
$startupLink = Join-Path ([Environment]::GetFolderPath('Startup')) '3DP.lnk'

function Say([string]$text) { Write-Host "3dp: $text" -ForegroundColor Cyan }
function Warn([string]$text) { Write-Host "3dp: $text" -ForegroundColor Yellow }

function Assert-NotRunning {
    $running = Get-Process -Name 3dp -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }
    if ($running) { throw "3dp is running from $Dir`: close it (Ctrl+C in its window), then run this again" }
}

function Set-UserPath([bool]$present) {
    $current = [Environment]::GetEnvironmentVariable('Path', 'User')
    if (-not $current) { $current = '' }
    $parts = @($current -split ';' | Where-Object { $_ -and $_ -ne $bin })
    if ($present) { $parts += $bin }
    $updated = $parts -join ';'
    if ($updated -ne $current) { [Environment]::SetEnvironmentVariable('Path', $updated, 'User') }
}

if ($Uninstall) {
    Assert-NotRunning
    foreach ($path in @($Dir, $menu, $startupLink)) {
        if (Test-Path $path) { Remove-Item -Recurse -Force $path }
    }
    Set-UserPath $false
    Say "removed. Your data is still in $(Join-Path $env:LOCALAPPDATA '3dp') (delete it by hand if you want)"
    return
}

# --- il pacchetto: quello accanto allo script, oppure scaricato dalla release ---
$work = $null
try {
    if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'bin\3dp.exe'))) {
        $source = $PSScriptRoot
        Say "installing the package in $source"
    } else {
        [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
        if ($Version -eq 'latest') {
            $url = "https://github.com/$repo/releases/latest/download/3dp-windows-x64.zip"
        } else {
            $url = "https://github.com/$repo/releases/download/$Version/3dp-windows-x64.zip"
        }
        $work = Join-Path ([IO.Path]::GetTempPath()) ('3dp-' + [guid]::NewGuid())
        New-Item -ItemType Directory $work | Out-Null
        Say "downloading $url"
        Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile (Join-Path $work '3dp.zip')
        Expand-Archive -Path (Join-Path $work '3dp.zip') -DestinationPath $work
        $source = Join-Path $work '3dp'
        if (-not (Test-Path (Join-Path $source 'bin\3dp.exe'))) { throw 'the package does not contain bin\3dp.exe' }
    }

    # --- copia ---
    Assert-NotRunning
    New-Item -ItemType Directory -Force $Dir | Out-Null
    foreach ($sub in @('bin', 'config', 'firmware')) {
        $target = Join-Path $Dir $sub
        if (Test-Path $target) { Remove-Item -Recurse -Force $target }
        Copy-Item -Recurse (Join-Path $source $sub) $target
    }
    Copy-Item (Join-Path $source 'INSTALL.md') $Dir -Force -ErrorAction SilentlyContinue
    $info = & $exe version
    if ($LASTEXITCODE -ne 0) { throw "the installed program does not start: $info" }
    Say "installed $info in $Dir"

    # --- comando 3dp nei terminali nuovi ---
    Set-UserPath $true
    if (($env:Path -split ';') -notcontains $bin) { $env:Path = "$env:Path;$bin" }

    # --- collegamenti: menu Start e, se chiesto, avvio con Windows ---
    $shell = New-Object -ComObject WScript.Shell
    function New-Link([string]$path, [string]$target, [string]$arguments, [int]$style) {
        $link = $shell.CreateShortcut($path)
        $link.TargetPath = $target
        $link.Arguments = $arguments
        $link.WorkingDirectory = $Dir
        $link.WindowStyle = $style # 1 normale, 7 ridotta a icona
        $link.IconLocation = "$exe,0"
        $link.Save()
    }
    New-Item -ItemType Directory -Force $menu | Out-Null
    New-Link (Join-Path $menu '3DP.lnk') $exe 'serve --open' 1
    New-Link (Join-Path $menu '3DP - stampante simulata.lnk') $exe 'serve --sim --speed 4 --open' 1
    # cmd /k: la finestra resta aperta e si legge l'esito
    New-Link (Join-Path $menu '3DP - carica il firmware.lnk') "$env:ComSpec" "/k `"`"$exe`" flash`"" 1
    Say "Start menu: 3DP, 3DP - stampante simulata, 3DP - carica il firmware"
    if ($Startup) {
        New-Link $startupLink $exe 'serve' 7
        Say 'the service starts when you log in to Windows'
    }

    # --- driver della scheda: i cloni CH340 non vanno con il driver WCH 3.8/3.9 ---
    $boards = @(Get-CimInstance Win32_PnPSignedDriver -Filter "DeviceClass='PORTS'" -ErrorAction SilentlyContinue |
            Where-Object { $_.HardWareID -like 'USB\VID_1A86&PID_7523*' })
    if ($boards.Count -eq 0) {
        Say 'no CH340 board connected now: when you connect it, Windows installs its driver'
    }
    foreach ($board in $boards) {
        if ($board.DriverVersion -match '^3\.(8|9)\.') {
            Warn "CH340 driver $($board.DriverVersion): on clone boards it fails with 'cannot configure COM'. Install 3.5.2019.1, see INSTALL.md"
        } else {
            Say "board $($board.DeviceName), driver $($board.DriverVersion)"
        }
    }

    if ($Flash) {
        & $exe flash
        if ($LASTEXITCODE -ne 0) { Warn 'flash failed: see the message above, then run 3dp flash again' }
    }

    Write-Host ''
    Say 'done. Next steps:'
    Write-Host '  - try it without a board:   3dp serve --sim --open   (or Start menu: 3DP - stampante simulata)'
    Write-Host '  - with the board connected: 3dp flash                (once, writes the firmware)'
    Write-Host '                              3dp serve --open         (or Start menu: 3DP)'
    Write-Host "  - page: http://127.0.0.1:7333   guide: $(Join-Path $Dir 'INSTALL.md')"
} finally {
    if ($work -and (Test-Path $work)) { Remove-Item -Recurse -Force $work }
}
