# Lance, suit ou arrête le streaming complet Gaia DR4 (GaiaSource, 2 813 fichiers / 586 Go SI)
# vers le Google Drive de Marc (`archives\gaia_dr4` résolu depuis `tuiles_dossier.txt`) sans fenêtre console.
# Usage :
#   pwsh -NoProfile -File pipeline/natif/lancer_gaia_dr4_complet.ps1 -Demarrer
#   pwsh -NoProfile -File pipeline/natif/lancer_gaia_dr4_complet.ps1 -Statut
#   pwsh -NoProfile -File pipeline/natif/lancer_gaia_dr4_complet.ps1 -Arreter
param(
    [switch]$Demarrer,
    [switch]$Statut,
    [switch]$Arreter,
    [int]$Simultanes = 4
)

$ErrorActionPreference = 'Stop'
$baseDir = 'C:\tmp\natif\gaia_dr4'
$racine = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$pidFile = Join-Path $baseDir 'flux_complet.pid'
$logFile = Join-Path $baseDir 'flux_complet.log'
$errFile = Join-Path $baseDir 'flux_complet.err'
$scriptPy = Join-Path $PSScriptRoot 'gaia_dr4_flux_complet.py'
$avFile = Join-Path $racine 'donnees\pc\avancement\gaia_dr4.txt'
$tuilesTxt = Join-Path $racine 'donnees\pc\tuiles_dossier.txt'

$sortieDir = $baseDir
if (Test-Path $tuilesTxt) {
    $tuilesLine = Get-Content $tuilesTxt -Encoding UTF8 | Where-Object { $_.Trim() -ne '' } | Select-Object -First 1
    if ($tuilesLine) {
        $driveRacine = Split-Path $tuilesLine.Trim() -Parent
        if ($driveRacine -and (Test-Path $driveRacine)) {
            $sortieDir = Join-Path $driveRacine 'archives\gaia_dr4'
        }
    }
}
$progFile = Join-Path $sortieDir 'progression.json'

function Get-RunningProcess {
    if (Test-Path $pidFile) {
        $procId = [int](Get-Content $pidFile -ErrorAction SilentlyContinue | Select-Object -First 1)
        if ($procId -gt 0) {
            $proc = Get-CimInstance Win32_Process -Filter "ProcessId=$procId" -ErrorAction SilentlyContinue
            if ($proc -and $proc.CommandLine -like '*gaia_dr4_flux_complet.py*') { return $proc }
        }
    }
    return Get-CimInstance Win32_Process -Filter "Name LIKE 'python%'" -ErrorAction SilentlyContinue |
        Where-Object { $_.CommandLine -like '*gaia_dr4_flux_complet.py*' } | Select-Object -First 1
}

if ($Arreter) {
    $proc = Get-RunningProcess
    if ($proc) {
        Stop-Process -Id $proc.ProcessId -Force
        if (Test-Path $pidFile) { Remove-Item $pidFile -Force -ErrorAction SilentlyContinue }
        "Arrêté (PID $($proc.ProcessId))."
    } else {
        "Aucun flux Gaia DR4 en cours."
    }
    exit 0
}

if ($Statut -or (-not $Demarrer -and -not $Arreter)) {
    $proc = Get-RunningProcess
    if ($proc) { "En cours (PID $($proc.ProcessId)) -> $sortieDir." } else { "Arrêté (-> $sortieDir)." }
    if (Test-Path $progFile) { Get-Content $progFile -Raw -Encoding UTF8 }
    if (Test-Path $avFile) { "Avancement :"; Get-Content $avFile -Raw -Encoding UTF8 }
    exit 0
}

$existant = Get-RunningProcess
if ($existant) {
    "Déjà en cours (PID $($existant.ProcessId)) -> $sortieDir."
    exit 0
}

New-Item -ItemType Directory -Force $baseDir, $sortieDir | Out-Null
$py = (Get-Command python).Source
$cmd = "cmd /c `"`"$py`" -B `"$scriptPy`" --simultanes $Simultanes --pause-fichier `"`" > `"$logFile`" 2> `"$errFile`"`""
$startup = New-CimInstance -ClassName Win32_ProcessStartup -Namespace root/cimv2 -Property @{ ShowWindow = [uint16]0 } -ClientOnly
$res = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{
    CommandLine = $cmd
    CurrentDirectory = $racine
    ProcessStartupInformation = $startup
}
if ($res.ReturnValue -ne 0) {
    throw "Échec Win32_Process.Create : code $($res.ReturnValue)"
}
Start-Sleep -Milliseconds 700
$pyProc = Get-CimInstance Win32_Process -Filter "Name LIKE 'python%'" -ErrorAction SilentlyContinue |
    Where-Object { $_.CommandLine -like '*gaia_dr4_flux_complet.py*' } | Select-Object -First 1
$finalPid = if ($pyProc) { $pyProc.ProcessId } else { $res.ProcessId }
Set-Content -Path $pidFile -Value "$finalPid" -Encoding ASCII
"Streaming Gaia DR4 démarré en arrière-plan sans fenêtre (PID $finalPid, destination : $sortieDir)."
