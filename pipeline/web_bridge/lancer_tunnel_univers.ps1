#requires -Version 5.1
<#
.SYNOPSIS
    Lanceur arrière-plan du pont Web UniversPC (`serveur_univers.py`) et du tunnel Cloudflare (`cloudflared`).

.DESCRIPTION
    - Démarre `serveur_univers.py` (port local 8765) et `cloudflared tunnel run` en processus détachés
      sans fenêtre visible, avec fichiers PID et rotation de journaux à 5 Mio dans `C:\tmp\natif\`.
    - Lit le jeton Cloudflare depuis `C:\Users\marcr\.cloudflared\univers-pc.token` sans JAMAIS
      l'afficher ni l'écrire dans les journaux.
    - Permet l'arrêt propre (`-Arreter`), la vérification (`-Statut`) et l'installation d'une tâche
      planifiée utilisateur sans droits administrateur (`-InstallerTache`, compatible `-Simuler`).
#>

[CmdletBinding()]
param(
    [switch]$Demarrer,
    [switch]$Arreter,
    [switch]$Statut,
    [switch]$InstallerTache,
    [switch]$Simuler,
    [int]$Port = 8765,
    [string]$TokenFichier = 'C:\Users\marcr\.cloudflared\univers-pc.token',
    [string]$CloudflaredExe = 'C:\Program Files (x86)\cloudflared\cloudflared.exe',
    [string]$NomTache = 'Univers-Web-Bridge',
    [string]$DossierRuntime = 'C:\tmp\natif',
    [string]$PythonExe = 'python'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$ScriptPath = $MyInvocation.MyCommand.Path
$ScriptDir = Split-Path -Parent $ScriptPath
$RepoRoot = (Resolve-Path (Join-Path $ScriptDir '..\..')).Path
$ServeurPy = Join-Path $ScriptDir 'serveur_univers.py'

$PidBridge = Join-Path $DossierRuntime 'web_bridge.pid'
$PidTunnel = Join-Path $DossierRuntime 'cloudflared_univers.pid'
$LogBridgeOut = Join-Path $DossierRuntime 'web_bridge.log'
$LogBridgeErr = Join-Path $DossierRuntime 'web_bridge.err.log'
$LogTunnelOut = Join-Path $DossierRuntime 'cloudflared_univers.log'
$LogTunnelErr = Join-Path $DossierRuntime 'cloudflared_univers.err.log'
$MaxLogBytes = 5 * 1024 * 1024

function Write-Info {
    param([string]$Message)
    $ts = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    Write-Output "[$ts] $Message"
}

function Rotate-LogIfNeeded {
    param([string]$Path)
    if (Test-Path -LiteralPath $Path) {
        try {
            $item = Get-Item -LiteralPath $Path -ErrorAction Stop
            if ($item.Length -ge $MaxLogBytes) {
                $backup = "$Path.1"
                if (Test-Path -LiteralPath $backup) {
                    Remove-Item -LiteralPath $backup -Force -ErrorAction SilentlyContinue
                }
                Move-Item -LiteralPath $Path -Destination $backup -Force
            }
        } catch {
            # Ignore les verrous transitoires
        }
    }
}

function Get-RunningProcessFromPidFile {
    param(
        [string]$PidPath,
        [string]$ExpectedPattern
    )
    if (-not (Test-Path -LiteralPath $PidPath)) {
        return $null
    }
    try {
        $raw = (Get-Content -LiteralPath $PidPath -Raw -ErrorAction Stop).Trim()
        $pidVal = 0
        if (-not [int]::TryParse($raw, [ref]$pidVal) -or $pidVal -le 0) {
            return $null
        }
        $proc = Get-Process -Id $pidVal -ErrorAction SilentlyContinue
        if ($null -eq $proc) {
            return $null
        }
        if ($ExpectedPattern -and ($proc.ProcessName -notmatch $ExpectedPattern)) {
            return $null
        }
        return $proc
    } catch {
        return $null
    }
}

function Resolve-Executable {
    param([string]$Candidate, [string]$FallbackName)
    if ($Candidate -and (Test-Path -LiteralPath $Candidate)) {
        return (Resolve-Path -LiteralPath $Candidate).Path
    }
    $cmd = Get-Command $Candidate -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    if ($FallbackName) {
        $cmd2 = Get-Command $FallbackName -ErrorAction SilentlyContinue
        if ($cmd2) { return $cmd2.Source }
    }
    return $null
}

function Get-BridgeHealth {
    param([int]$TargetPort)
    try {
        return Invoke-RestMethod -Uri "http://127.0.0.1:$TargetPort/health" -Method Get -TimeoutSec 2 -ErrorAction Stop
    } catch {
        return $null
    }
}

function Start-DetachedHidden {
    param(
        [string]$CommandLine,
        [string]$WorkingDirectory
    )
    try {
        $startup = New-CimInstance -ClassName Win32_ProcessStartup -Namespace root/cimv2 -Property @{ ShowWindow = [uint16]0 } -ClientOnly
        $res = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{
            CommandLine = $CommandLine
            CurrentDirectory = $WorkingDirectory
            ProcessStartupInformation = $startup
        }
        if ($res.ReturnValue -eq 0 -and $res.ProcessId) {
            return [int]$res.ProcessId
        }
    } catch {
    }
    return 0
}

function Start-WebStack {
    if (-not (Test-Path -LiteralPath $ServeurPy)) {
        throw "Script pont introuvable : $ServeurPy"
    }
    if (-not (Test-Path -LiteralPath $DossierRuntime)) {
        New-Item -ItemType Directory -Path $DossierRuntime -Force | Out-Null
    }

    $pythonPath = Resolve-Executable -Candidate $PythonExe -FallbackName 'python.exe'
    if (-not $pythonPath) {
        throw "Interpréteur Python introuvable ($PythonExe)."
    }

    $cloudflaredPath = Resolve-Executable -Candidate $CloudflaredExe -FallbackName 'cloudflared'
    if (-not $cloudflaredPath) {
        throw "Exécutable cloudflared introuvable ($CloudflaredExe)."
    }

    if (-not (Test-Path -LiteralPath $TokenFichier)) {
        throw "Fichier de jeton Cloudflare introuvable : $TokenFichier"
    }
    $token = (Get-Content -LiteralPath $TokenFichier -Raw -ErrorAction Stop).Trim()
    if ([string]::IsNullOrWhiteSpace($token)) {
        throw "Le fichier de jeton Cloudflare est vide : $TokenFichier"
    }

    if ($Simuler) {
        Write-Info "[SIMULER] Démarrerait le pont Web : $pythonPath -u $ServeurPy --port $Port"
        Write-Info "[SIMULER] Démarrerait le tunnel Cloudflare : $cloudflaredPath tunnel run --token <MASQUE> (source: $TokenFichier)"
        return
    }

    # 1. Pont HTTP/WebSocket local
    $existingBridge = Get-RunningProcessFromPidFile -PidPath $PidBridge -ExpectedPattern 'python'
    $healthNow = Get-BridgeHealth -TargetPort $Port
    if ($existingBridge) {
        Write-Info "Pont Web déjà actif (PID $($existingBridge.Id))."
    } elseif ($healthNow -and $healthNow.ok) {
        Write-Info "Un pont Web répond déjà sur http://127.0.0.1:$Port/health."
    } else {
        Rotate-LogIfNeeded -Path $LogBridgeOut
        Rotate-LogIfNeeded -Path $LogBridgeErr
        $bridgeCmd = "`"$pythonPath`" -u `"$ServeurPy`" --port $Port --log-file `"$LogBridgeOut`""
        $bridgePid = Start-DetachedHidden -CommandLine $bridgeCmd -WorkingDirectory $RepoRoot
        if ($bridgePid -le 0) {
            $bridgeProc = Start-Process `
                -FilePath $pythonPath `
                -ArgumentList @('-u', $ServeurPy, '--port', "$Port", '--log-file', $LogBridgeOut) `
                -WorkingDirectory $RepoRoot `
                -WindowStyle Hidden `
                -PassThru
            $bridgePid = $bridgeProc.Id
        }
        Set-Content -LiteralPath $PidBridge -Value "$bridgePid" -Encoding ASCII
        Write-Info "Pont Web démarré (PID $bridgePid) sur http://127.0.0.1:$Port"
    }

    # Attente courte que /health réponde
    $ready = $false
    for ($i = 0; $i -lt 15; $i++) {
        $h = Get-BridgeHealth -TargetPort $Port
        if ($h -and $h.ok) { $ready = $true; break }
        Start-Sleep -Milliseconds 200
    }
    if (-not $ready) {
        Write-Info "Avertissement : /health ne répond pas encore sur le port $Port (voir $LogBridgeErr)."
    }

    # 2. Tunnel Cloudflare (jeton passé directement sans journalisation)
    $existingTunnel = Get-RunningProcessFromPidFile -PidPath $PidTunnel -ExpectedPattern 'cloudflared'
    if ($existingTunnel) {
        Write-Info "Tunnel Cloudflare déjà actif (PID $($existingTunnel.Id))."
    } else {
        Rotate-LogIfNeeded -Path $LogTunnelOut
        Rotate-LogIfNeeded -Path $LogTunnelErr
        $tunnelCmd = "`"$cloudflaredPath`" tunnel --logfile `"$LogTunnelOut`" run --token $token"
        $tunnelPid = Start-DetachedHidden -CommandLine $tunnelCmd -WorkingDirectory $DossierRuntime
        if ($tunnelPid -le 0) {
            $tunnelProc = Start-Process `
                -FilePath $cloudflaredPath `
                -ArgumentList @('tunnel', '--logfile', $LogTunnelOut, 'run', '--token', $token) `
                -WorkingDirectory $DossierRuntime `
                -WindowStyle Hidden `
                -PassThru
            $tunnelPid = $tunnelProc.Id
        }
        Set-Content -LiteralPath $PidTunnel -Value "$tunnelPid" -Encoding ASCII
        Write-Info "Tunnel Cloudflare démarré (PID $tunnelPid) — jeton masqué."
    }
}

function Stop-ByPidFile {
    param(
        [string]$PidPath,
        [string]$Label,
        [string]$ExpectedPattern
    )
    $proc = Get-RunningProcessFromPidFile -PidPath $PidPath -ExpectedPattern $ExpectedPattern
    if ($proc) {
        if ($Simuler) {
            Write-Info "[SIMULER] Arrêterait $Label (PID $($proc.Id))."
            return
        }
        Write-Info "Arrêt de $Label (PID $($proc.Id))…"
        try {
            Stop-Process -Id $proc.Id -ErrorAction SilentlyContinue
            $waited = 0
            while ($waited -lt 30) {
                if (-not (Get-Process -Id $proc.Id -ErrorAction SilentlyContinue)) { break }
                Start-Sleep -Milliseconds 100
                $waited++
            }
            if (Get-Process -Id $proc.Id -ErrorAction SilentlyContinue) {
                Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
            }
        } catch {
            # Processus déjà terminé
        }
    } else {
        Write-Info "$Label déjà arrêté."
    }
    if (-not $Simuler -and (Test-Path -LiteralPath $PidPath)) {
        Remove-Item -LiteralPath $PidPath -Force -ErrorAction SilentlyContinue
    }
}

function Stop-WebStack {
    Stop-ByPidFile -PidPath $PidTunnel -Label 'Tunnel Cloudflare' -ExpectedPattern 'cloudflared'
    Stop-ByPidFile -PidPath $PidBridge -Label 'Pont Web UniversPC' -ExpectedPattern 'python'
}

function Show-WebStatus {
    $bridgeProc = Get-RunningProcessFromPidFile -PidPath $PidBridge -ExpectedPattern 'python'
    $tunnelProc = Get-RunningProcessFromPidFile -PidPath $PidTunnel -ExpectedPattern 'cloudflared'
    $health = Get-BridgeHealth -TargetPort $Port

    Write-Info "=== Statut Univers Web Bridge (port $Port) ==="
    if ($bridgeProc) {
        Write-Info "Pont Web (PID)       : ACTIF (PID $($bridgeProc.Id))"
    } else {
        Write-Info "Pont Web (PID)       : INACTIF"
    }
    if ($health -and $health.ok) {
        Write-Info "Santé /health        : OK | moteur=$($health.engine_state) | actif=$($health.engine_running) | clients=$($health.clients) | pause=$($health.pause_owner)"
    } else {
        Write-Info "Santé /health        : HORS LIGNE (http://127.0.0.1:$Port/health)"
    }
    if ($tunnelProc) {
        Write-Info "Tunnel Cloudflare    : ACTIF (PID $($tunnelProc.Id))"
    } else {
        Write-Info "Tunnel Cloudflare    : INACTIF"
    }
    Write-Info "Jeton Cloudflare     : $(if (Test-Path -LiteralPath $TokenFichier) { 'présent (contenu masqué)' } else { 'ABSENT' })"
    Write-Info "Journaux             : $LogBridgeOut | $LogTunnelOut"
}

function Install-ScheduledTaskUser {
    $shellExe = Resolve-Executable -Candidate 'pwsh' -FallbackName 'powershell.exe'
    if (-not $shellExe) { $shellExe = 'powershell.exe' }

    $resolvedScript = (Resolve-Path -LiteralPath $ScriptPath).Path
    $argLine = "-NoProfile -NonInteractive -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$resolvedScript`" -Demarrer -Port $Port"

    if ($Simuler) {
        Write-Info "[SIMULER] Tâche planifiée utilisateur : $NomTache"
        Write-Info "[SIMULER] Déclencheur : Ouverture de session ($env:USERNAME), RunLevel=Limited (sans administrateur)"
        Write-Info "[SIMULER] Action      : $shellExe $argLine"
        return
    }

    $action = New-ScheduledTaskAction -Execute $shellExe -Argument $argLine -WorkingDirectory $RepoRoot
    $trigger = New-ScheduledTaskTrigger -AtLogOn -User $env:USERNAME
    $settings = New-ScheduledTaskSettingsSet `
        -AllowStartIfOnBatteries `
        -DontStopIfGoingOnBatteries `
        -StartWhenAvailable `
        -MultipleInstances IgnoreNew `
        -ExecutionTimeLimit (New-TimeSpan -Hours 0) `
        -RestartCount 3 `
        -RestartInterval (New-TimeSpan -Minutes 1)
    $principal = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive -RunLevel Limited

    Register-ScheduledTask `
        -TaskName $NomTache `
        -Description 'Démarre le pont Web UniversPC (0 % GPU au repos) et le tunnel Cloudflare à l''ouverture de session.' `
        -Action $action `
        -Trigger $trigger `
        -Settings $settings `
        -Principal $principal `
        -Force | Out-Null

    Write-Info "Tâche planifiée '$NomTache' installée pour $env:USERNAME (RunLevel Limited)."
}

# Routage des modes
if (-not ($Demarrer -or $Arreter -or $Statut -or $InstallerTache)) {
    $Statut = $true
}

if ($Arreter) {
    Stop-WebStack
}
if ($InstallerTache) {
    Install-ScheduledTaskUser
}
if ($Demarrer) {
    Start-WebStack
}
if ($Statut) {
    Show-WebStatus
}
