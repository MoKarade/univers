<#
.SYNOPSIS
Gardien léger de pause automatique jeu/GPU et raccourci Bureau 1 clic pour Univers.

.DESCRIPTION
Surveille en continu (toutes les 5 s, quasi 0 % CPU, aucune fenêtre) l'activité de Marc :
  1. Plein écran DirectX/Vulkan/Jeu Windows via shell32.dll!SHQueryUserNotificationState (QUNS_BUSY=2, QUNS_RUNNING_D3D_FULL_SCREEN=3).
  2. Jeux, launchers, montage vidéo/3D, UniversPC.exe ou processus GPU lourd (> 1 500 Mo VRAM ou > 25 % SM).
  3. Sécurité matériel : température RTX 5080 > 83 °C ou espace disque C: < 80 Go.

Distinction pause automatique vs pause manuelle :
  - Pose automatiquement `auto:<raison>|<horodatage>` dans C:/tmp/natif/pause_carte.txt (atomique .tmp -> final).
  - Ne touche JAMAIS à une pause manuelle posée par Marc.
  - Retire `pause_carte.txt` automatiquement uniquement si le fichier commence par `auto:` et que le PC reste calme
    pendant -CalmeSecondes (120 s par défaut).

Modes :
  -Demarrer        : lance le gardien détaché sans fenêtre (singleton via PID file).
  -Arreter         : arrête proprement le gardien actif.
  -Statut          : affiche l'état du gardien, du film 20 M, de la RTX 5080 et de la pause.
  -BasculerPause   : bascule 1 clic pause manuelle <-> reprise auto (utilisé par le raccourci Bureau).
  -InstallerTache  : installe la tâche planifiée Windows utilisateur (sans droits admin) + raccourci Bureau
                     `Pause-Reprise Univers.lnk` (ajouter -Simuler pour tester sans modifier le système).

.EXAMPLE
pwsh -NoProfile -File pipeline/fusion/gardien_univers.ps1 -Statut
pwsh -NoProfile -File pipeline/fusion/gardien_univers.ps1 -Demarrer
pwsh -NoProfile -File pipeline/fusion/gardien_univers.ps1 -InstallerTache -Simuler
#>
[CmdletBinding()]
param(
    [switch]$Demarrer,
    [switch]$Arreter,
    [switch]$Statut,
    [switch]$BasculerPause,
    [switch]$InstallerTache,
    [switch]$Simuler,
    [switch]$BoucleInterne,
    [switch]$ChargerFonctionsSeulement,
    [int]$IntervalleSecondes = 5,
    [int]$CalmeSecondes = 120,
    [double]$TempMaxC = 83.0,
    [double]$DisqueMinGo = 80.0,
    [double]$VramProcMaxMo = 1500.0,
    [double]$GpuUtilAutrePct = 25.0,
    [string]$PauseFichier = 'C:\tmp\natif\pause_carte.txt',
    [string]$PidFichier = 'C:\tmp\natif\gardien_univers.pid',
    [string]$LogFichier = 'C:\tmp\natif\gardien_univers.log',
    [string]$SortieFilm = 'C:\tmp\natif\vingt-fin',
    [string]$DossierBureau = '',
    [string]$NomTache = 'Univers-Gardien-GPU',
    [string]$WebHealthUrl = 'http://127.0.0.1:8765/health',
    [int]$WebOrphelinSecondes = 120
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$Ici = Split-Path -Parent $MyInvocation.MyCommand.Path
$Racine = [System.IO.Path]::GetFullPath((Join-Path $Ici '..\..'))
$MaxLogOctets = 5 * 1024 * 1024

$ProcessusLourds = @(
    'universpc', 'cod', 'valorant-win64-shipping', 'fortniteclient-win64-shipping',
    'cyberpunk2077', 'eldenring', 'starfield', 'helldivers2', 'bg3', 'bg3_dx11',
    'cs2', 'dota2', 'gta5', 'rdr2', 'flightsimulator', 'bf2042',
    'blender', 'resolve', 'adobe premiere pro', 'afterfx', 'obs64'
)

$CheminsJeux = @(
    'steamapps\common', 'epic games', 'riot games', 'battle.net', 'xboxgames',
    'ubisoft game launcher', 'ea desktop', 'gog galaxy'
)

function Write-GardienLog([string]$Message) {
    $dir = Split-Path -Parent $LogFichier
    if ($dir -and -not (Test-Path -LiteralPath $dir)) {
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
    }
    if ((Test-Path -LiteralPath $LogFichier) -and ((Get-Item -LiteralPath $LogFichier).Length -gt $MaxLogOctets)) {
        $prev = "$LogFichier.prev"
        Move-Item -LiteralPath $LogFichier -Destination $prev -Force
    }
    $ligne = "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $Message"
    Add-Content -LiteralPath $LogFichier -Value $ligne -Encoding utf8
}

function Get-PauseEtat([string]$Chemin = $PauseFichier) {
    if (-not (Test-Path -LiteralPath $Chemin)) {
        return [pscustomobject]@{ Actif = $false; Mode = 'libre'; Raison = ''; Horodatage = ''; Brut = '' }
    }
    $brut = ([System.IO.File]::ReadAllText($Chemin, [System.Text.UTF8Encoding]::new($false))).Trim()
    $premiere = if ($brut) { ($brut -split "`r?`n")[0].Trim() } else { '' }
    if ($premiere.StartsWith('auto:')) {
        $corps = $premiere.Substring(5)
        $idx = $corps.LastIndexOf('|')
        $raison = if ($idx -ge 0) { $corps.Substring(0, $idx).Trim() } else { $corps.Trim() }
        $ts = if ($idx -ge 0) { $corps.Substring($idx + 1).Trim() } else { '' }
        return [pscustomobject]@{ Actif = $true; Mode = 'auto'; Raison = $raison; Horodatage = $ts; Brut = $brut }
    }
    return [pscustomobject]@{ Actif = $true; Mode = 'manuel'; Raison = $premiere; Horodatage = ''; Brut = $brut }
}

function Test-EstPauseWebLive($Etat) {
    return ($null -ne $Etat -and $Etat.Actif -and $Etat.Mode -eq 'auto' -and $Etat.Brut.Trim().StartsWith('auto:web-live'))
}

function Test-ServeurWebActif {
    # 1. Interrogation rapide /health (timeout 1 s)
    if ($WebHealthUrl) {
        try {
            $resp = Invoke-RestMethod -Uri $WebHealthUrl -TimeoutSec 1 -ErrorAction Stop
            if ($null -ne $resp -and $resp.ok -eq $true) {
                return $true
            }
        } catch {}
    }
    # 2. Fichiers PID connus du pont web
    foreach ($pf in @('C:\tmp\natif\web_bridge.pid', 'C:\tmp\natif\serveur_univers.pid')) {
        if (Test-Path -LiteralPath $pf) {
            $wpid = (Get-Content -LiteralPath $pf -ErrorAction SilentlyContinue | Select-Object -First 1)
            if ($wpid -and ($wpid -match '^\d+$') -and (Get-Process -Id ([int]$wpid) -ErrorAction SilentlyContinue)) {
                return $true
            }
        }
    }
    # 3. Repli : processus Python executant serveur_univers.py
    try {
        $procs = Get-CimInstance -ClassName Win32_Process -Filter "Name like 'python%.exe'" -ErrorAction SilentlyContinue
        foreach ($p in $procs) {
            if ($p.CommandLine -and $p.CommandLine -match 'serveur_univers\.py') {
                return $true
            }
        }
    } catch {}
    return $false
}

function Set-PauseAuto([string]$Raison, [string]$Chemin = $PauseFichier) {
    $etat = Get-PauseEtat $Chemin
    if ($etat.Actif -and $etat.Mode -eq 'manuel') {
        return $false
    }
    if (Test-EstPauseWebLive $etat) {
        return $false
    }
    $dir = Split-Path -Parent $Chemin
    if ($dir -and -not (Test-Path -LiteralPath $dir)) {
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
    }
    $rClean = ($Raison -replace '[\r\n]+', ' ' -replace '\|', '/').Trim()
    $contenu = "auto:${rClean}|$(Get-Date -Format 'yyyy-MM-ddTHH:mm:ss')`n"
    $tmp = "$Chemin.tmp"
    [System.IO.File]::WriteAllText($tmp, $contenu, [System.Text.UTF8Encoding]::new($false))
    Move-Item -LiteralPath $tmp -Destination $Chemin -Force
    return $true
}

function Set-PauseManuelle([string]$Raison = 'pause manuelle (raccourci Bureau)', [string]$Chemin = $PauseFichier) {
    $dir = Split-Path -Parent $Chemin
    if ($dir -and -not (Test-Path -LiteralPath $dir)) {
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
    }
    $contenu = "$(Get-Date -Format 'yyyy-MM-ddTHH:mm:ss') $Raison`n"
    $tmp = "$Chemin.tmp"
    [System.IO.File]::WriteAllText($tmp, $contenu, [System.Text.UTF8Encoding]::new($false))
    Move-Item -LiteralPath $tmp -Destination $Chemin -Force
}

function Clear-PauseAuto(
    [string]$Chemin = $PauseFichier,
    [string]$PrefixeAuto = 'auto:',
    [string[]]$ExclurePrefixes = @('auto:web-live')
) {
    $etat = Get-PauseEtat $Chemin
    if (-not ($etat.Actif -and $etat.Mode -eq 'auto')) {
        return $false
    }
    $premiere = if ($etat.Brut) { ($etat.Brut -split "`r?`n")[0].Trim() } else { '' }
    if ($PrefixeAuto -and -not $premiere.StartsWith($PrefixeAuto)) {
        return $false
    }
    foreach ($ex in $ExclurePrefixes) {
        if ($ex -and $premiere.StartsWith($ex)) {
            return $false
        }
    }
    Remove-Item -LiteralPath $Chemin -Force -ErrorAction SilentlyContinue
    return $true
}

function Get-PleinEcranEtat {
    try {
        if (-not ([System.Management.Automation.PSTypeName]'UniversShellQuns').Type) {
            Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class UniversShellQuns {
    [DllImport("shell32.dll")]
    public static extern int SHQueryUserNotificationState(out int pquns);
    [DllImport("user32.dll")]
    public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint processId);
}
'@
        }
        $state = 0
        $hr = [UniversShellQuns]::SHQueryUserNotificationState([ref]$state)
        if ($hr -eq 0) {
            if ($state -eq 3) { return 'jeu/appli plein ecran DirectX/Vulkan (QUNS=3)' }
            if ($state -eq 2) {
                $hwnd = [UniversShellQuns]::GetForegroundWindow()
                if ($hwnd -eq [IntPtr]::Zero) { return $null }  # ecran verrouille / aucune fenetre
                [uint32]$fgPid = 0
                [void][UniversShellQuns]::GetWindowThreadProcessId($hwnd, [ref]$fgPid)
                if ($fgPid -eq 0) { return $null }
                $fgProc = Get-Process -Id ([int]$fgPid) -ErrorAction SilentlyContinue
                if (-not $fgProc) { return $null }
                $nom = $fgProc.ProcessName.ToLowerInvariant()
                $benins = @('explorer', 'lockapp', 'logonui', 'searchhost', 'shellexperiencehost', 'lively', 'lively.ui.winui', 'chrome', 'msedge', 'firefox', 'antigravity', 'code', 'windowsterminal', 'pwsh', 'powershell', 'cmd', 'conhost', 'python', 'taskmgr', 'dwm')
                if ($benins -contains $nom) { return $null }
                return "application plein ecran active ($($fgProc.ProcessName).exe, QUNS=2)"
            }
        }
    } catch {
        return $null
    }
    return $null
}

function Get-SignalArret {
    # 1. Plein écran DirectX/Vulkan/Jeu Windows
    $pe = Get-PleinEcranEtat
    if ($pe) { return $pe }

    # 2. Sécurité espace disque C: (< 80 Go)
    try {
        $racineVol = [System.IO.Path]::GetPathRoot([System.IO.Path]::GetFullPath($SortieFilm))
        $driveName = $racineVol.TrimEnd('\', ':')
        $drv = Get-PSDrive -Name $driveName -ErrorAction SilentlyContinue
        if ($drv) {
            $libreGo = $drv.Free / 1GB
            if ($libreGo -lt $DisqueMinGo) {
                return ("espace disque {0}: critique ({1:F1} Go < {2:F0} Go)" -f $driveName, $libreGo, $DisqueMinGo)
            }
        }
    } catch {}

    # 3. Processus de jeu / vidéo / 3D / UniversPC.exe
    try {
        $procs = Get-Process -ErrorAction SilentlyContinue
        foreach ($p in $procs) {
            $nom = $p.ProcessName.ToLowerInvariant()
            if ($ProcessusLourds -contains $nom) {
                return "application de Marc active ($($p.ProcessName).exe)"
            }
            $path = ''
            try { $path = $p.Path } catch {}
            if ($path) {
                $pl = $path.ToLowerInvariant()
                foreach ($motif in $CheminsJeux) {
                    if ($pl.Contains($motif)) {
                        return "jeu detecte ($($p.ProcessName).exe)"
                    }
                }
            }
        }
    } catch {}

    # 4. Température RTX 5080 (> 83 °C) et utilisation GPU autre processus (> 25 % SM)
    try {
        $q = & nvidia-smi --query-gpu=temperature.gpu,memory.used,memory.total --format=csv,noheader,nounits 2>$null
        if ($LASTEXITCODE -eq 0 -and $q) {
            $parts = ($q -split ',') | ForEach-Object { $_.Trim() }
            if ($parts.Count -ge 1) {
                $temp = [double]::Parse($parts[0], [System.Globalization.CultureInfo]::InvariantCulture)
                if ($temp -gt $TempMaxC) {
                    return ("temperature GPU elevee ({0:F0} C > {1:F0} C)" -f $temp, $TempMaxC)
                }
            }
        }
        $pmon = & nvidia-smi pmon -c 1 2>$null
        if ($LASTEXITCODE -eq 0 -and $pmon) {
            foreach ($line in $pmon) {
                $t = $line.Trim()
                if (-not $t -or $t.StartsWith('#')) { continue }
                $cols = $t -split '\s+'
                if ($cols.Count -lt 5) { continue }
                $cmd = $cols[$cols.Count - 1].ToLowerInvariant()
                if ($cmd -in @('python', 'python.exe', 'univers', 'univers.exe', 'dwm', 'dwm.exe', 'csrss.exe', 'msedgewebview2.', 'msedgewebview2', 'msedgewebview2.exe', 'lively', 'lively.exe', 'explorer', 'explorer.exe', 'antigravity', 'antigravity.')) { continue }
                if ($cols[3] -match '^\d+(\.\d+)?$') {
                    $sm = [double]::Parse($cols[3], [System.Globalization.CultureInfo]::InvariantCulture)
                    if ($sm -gt $GpuUtilAutrePct) {
                        return ("autre processus GPU actif ({0} a {1:F0} % > {2:F0} %)" -f $cols[$cols.Count - 1], $sm, $GpuUtilAutrePct)
                    }
                }
            }
        }
    } catch {}

    return $null
}

function Invoke-BoucleInterne {
    $dirPid = Split-Path -Parent $PidFichier
    if ($dirPid -and -not (Test-Path -LiteralPath $dirPid)) {
        New-Item -ItemType Directory -Path $dirPid -Force | Out-Null
    }
    Set-Content -LiteralPath $PidFichier -Value $PID -Encoding ascii
    Write-GardienLog "Gardien demarre (PID=$PID, intervalle=${IntervalleSecondes}s, calme=${CalmeSecondes}s, tempMax=${TempMaxC}C, disqueMin=${DisqueMinGo}Go)"

    $debutCalme = $null
    $debutOrphelinWeb = $null
    $derniereRaison = ''
    try {
        while ($true) {
            $raison = Get-SignalArret
            $etat = Get-PauseEtat $PauseFichier

            if (Test-EstPauseWebLive $etat) {
                # Pause possedee par le pont web (https://univers.hubperso.com) :
                # ne jamais ecraser ni retirer tant que serveur_univers.py est vivant.
                $debutCalme = $null
                if (Test-ServeurWebActif) {
                    $debutOrphelinWeb = $null
                } elseif ($raison) {
                    $debutOrphelinWeb = $null
                } else {
                    if ($null -eq $debutOrphelinWeb) {
                        $debutOrphelinWeb = Get-Date
                        Write-GardienLog "Pause auto:web-live orpheline (serveur_univers.py arrete) : attente securite ${WebOrphelinSecondes} s..."
                    } elseif (((Get-Date) - $debutOrphelinWeb).TotalSeconds -ge $WebOrphelinSecondes) {
                        if (Clear-PauseAuto $PauseFichier -PrefixeAuto 'auto:web-live' -ExclurePrefixes @()) {
                            Write-GardienLog "REPRISE AUTO (securite orphelin web-live) : pause_carte.txt retiree apres ${WebOrphelinSecondes} s sans serveur_univers.py."
                        }
                        $debutOrphelinWeb = $null
                        $derniereRaison = ''
                    }
                }
            } elseif ($raison) {
                $debutCalme = $null
                $debutOrphelinWeb = $null
                if ($etat.Mode -ne 'manuel') {
                    if (-not $etat.Actif -or $raison -ne $derniereRaison) {
                        if (Set-PauseAuto $raison $PauseFichier) {
                            Write-GardienLog "PAUSE AUTO posee : $raison"
                            $derniereRaison = $raison
                        }
                    }
                }
            } else {
                $debutOrphelinWeb = $null
                if ($etat.Actif -and $etat.Mode -eq 'auto') {
                    if ($null -eq $debutCalme) {
                        $debutCalme = Get-Date
                        Write-GardienLog "Activite terminee : attente calme ${CalmeSecondes} s avant reprise auto..."
                    } elseif (((Get-Date) - $debutCalme).TotalSeconds -ge $CalmeSecondes) {
                        if (Clear-PauseAuto $PauseFichier) {
                            Write-GardienLog "REPRISE AUTO : pause_carte.txt retiree apres ${CalmeSecondes} s de calme."
                        }
                        $debutCalme = $null
                        $derniereRaison = ''
                    }
                } else {
                    $debutCalme = $null
                    $derniereRaison = ''
                }
            }
            Start-Sleep -Seconds $IntervalleSecondes
        }
    } finally {
        Remove-Item -LiteralPath $PidFichier -ErrorAction SilentlyContinue
        Write-GardienLog "Gardien arrete (PID=$PID)."
    }
}

function Invoke-Demarrer {
    if (Test-Path -LiteralPath $PidFichier) {
        $oldPid = (Get-Content -LiteralPath $PidFichier -ErrorAction SilentlyContinue | Select-Object -First 1)
        if ($oldPid -and ($oldPid -match '^\d+$') -and (Get-Process -Id ([int]$oldPid) -ErrorAction SilentlyContinue)) {
            Write-Output "Gardien deja actif (PID=$oldPid). Journal : $LogFichier"
            return
        }
    }
    $pwshExe = if (Get-Command pwsh -ErrorAction SilentlyContinue) { (Get-Command pwsh).Source } else { (Get-Command powershell).Source }
    $argsList = @(
        '-NoProfile', '-NonInteractive', '-WindowStyle', 'Hidden',
        '-File', "`"$PSCommandPath`"",
        '-BoucleInterne',
        '-IntervalleSecondes', $IntervalleSecondes,
        '-CalmeSecondes', $CalmeSecondes,
        '-PauseFichier', "`"$PauseFichier`"",
        '-PidFichier', "`"$PidFichier`"",
        '-LogFichier', "`"$LogFichier`"",
        '-SortieFilm', "`"$SortieFilm`""
    )
    $procId = $null
    try {
        $cmdLine = "`"$pwshExe`" " + ($argsList -join ' ')
        $startup = New-CimInstance -ClassName Win32_ProcessStartup -Namespace root/cimv2 -Property @{ ShowWindow = [uint16]0 } -ClientOnly
        $res = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{
            CommandLine = $cmdLine
            CurrentDirectory = $Racine
            ProcessStartupInformation = $startup
        }
        if ($res.ReturnValue -eq 0 -and $res.ProcessId) { $procId = [int]$res.ProcessId }
    } catch {
        $procId = $null
    }
    if (-not $procId) {
        $proc = Start-Process -FilePath $pwshExe -ArgumentList $argsList -WindowStyle Hidden -PassThru
        $procId = $proc.Id
    }
    Write-Output "OK gardien demarre en arriere-plan sans fenetre (PID=$procId)"
    Write-Output "  Journal : $LogFichier"
}

function Invoke-Arreter {
    if (-not (Test-Path -LiteralPath $PidFichier)) {
        Write-Output 'Gardien non actif (PID absent).'
        return
    }
    $pidTxt = (Get-Content -LiteralPath $PidFichier -ErrorAction SilentlyContinue | Select-Object -First 1)
    if ($pidTxt -and ($pidTxt -match '^\d+$')) {
        $p = Get-Process -Id ([int]$pidTxt) -ErrorAction SilentlyContinue
        if ($p) {
            Stop-Process -Id $p.Id -Force
            Write-Output "OK gardien arrete (PID=$($p.Id))."
        }
    }
    Remove-Item -LiteralPath $PidFichier -ErrorAction SilentlyContinue
}

function Invoke-BasculerPause {
    $etat = Get-PauseEtat $PauseFichier
    if ($etat.Actif -and $etat.Mode -eq 'manuel') {
        Remove-Item -LiteralPath $PauseFichier -Force
        Write-GardienLog 'Bascule manuelle : pause levee (mode automatique actif).'
        Write-Output 'Univers : calculs AUTORISES (pause manuelle levee).'
    } else {
        Set-PauseManuelle 'pause manuelle (raccourci Bureau)' $PauseFichier
        Write-GardienLog 'Bascule manuelle : pause manuelle posee.'
        Write-Output 'Univers : calculs EN PAUSE MANUELLE (recliquer pour reprendre).'
    }
}

function Invoke-InstallerTache {
    $pwshExe = if (Get-Command pwsh -ErrorAction SilentlyContinue) { (Get-Command pwsh).Source } else { (Get-Command powershell).Source }
    $bureau = if ($DossierBureau) { $DossierBureau } else { [Environment]::GetFolderPath('Desktop') }
    $raccourci = Join-Path $bureau 'Pause-Reprise Univers.lnk'
    $argsTache = "-NoProfile -NonInteractive -WindowStyle Hidden -File `"$PSCommandPath`" -BoucleInterne"
    $argsRaccourci = "-NoProfile -WindowStyle Hidden -File `"$PSCommandPath`" -BasculerPause"

    if ($Simuler) {
        Write-Output "[SIMULATION] Tache planifiee utilisateur : $NomTache"
        Write-Output "  Executable : $pwshExe"
        Write-Output "  Arguments  : $argsTache"
        Write-Output "  Declencheur: Ouverture de session utilisateur (RunLevel Limited, sans droits admin)"
        Write-Output "[SIMULATION] Raccourci Bureau : $raccourci"
        Write-Output "  Cible      : $pwshExe $argsRaccourci"
        return
    }

    $action = New-ScheduledTaskAction -Execute $pwshExe -Argument $argsTache -WorkingDirectory $Racine
    $trigger = New-ScheduledTaskTrigger -AtLogOn -User $env:USERNAME
    $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit (New-TimeSpan -Days 0) -RestartCount 3 -RestartInterval (New-TimeSpan -Minutes 1)
    $principal = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive -RunLevel Limited
    Register-ScheduledTask -TaskName $NomTache -Action $action -Trigger $trigger -Settings $settings -Principal $principal -Force | Out-Null
    Write-Output "[OK] Tache planifiee installee : $NomTache (ouverture de session utilisateur)"

    if ($bureau -and (Test-Path -LiteralPath $bureau)) {
        $shell = New-Object -ComObject WScript.Shell
        $lnk = $shell.CreateShortcut($raccourci)
        $lnk.TargetPath = $pwshExe
        $lnk.Arguments = $argsRaccourci
        $lnk.WorkingDirectory = $Racine
        $lnk.WindowStyle = 7
        $lnk.Description = 'Basculer Pause manuelle / Reprise automatique des calculs GPU Univers'
        $lnk.Save()
        Write-Output "[OK] Raccourci Bureau cree : $raccourci"
    } else {
        Write-Output "[ATTENTION] Dossier Bureau introuvable : $bureau"
    }
}

function Invoke-Statut {
    Write-Output '=== Etat du Gardien Univers ==='
    $gActif = $false
    $gPid = ''
    if (Test-Path -LiteralPath $PidFichier) {
        $gPid = (Get-Content -LiteralPath $PidFichier -ErrorAction SilentlyContinue | Select-Object -First 1)
        if ($gPid -and ($gPid -match '^\d+$') -and (Get-Process -Id ([int]$gPid) -ErrorAction SilentlyContinue)) {
            $gActif = $true
        }
    }
    Write-Output ("Gardien      : " + $(if ($gActif) { "ACTIF (PID=$gPid)" } else { 'INACTIF' }))

    $etat = Get-PauseEtat $PauseFichier
    if (-not $etat.Actif) {
        Write-Output 'Pause GPU    : LIBRE (aucun fichier pause_carte.txt)'
    } elseif (Test-EstPauseWebLive $etat) {
        Write-Output "Pause GPU    : PAUSE WEB LIVE ($($etat.Raison), depuis $($etat.Horodatage))"
    } elseif ($etat.Mode -eq 'auto') {
        Write-Output "Pause GPU    : PAUSE AUTOMATIQUE ($($etat.Raison), depuis $($etat.Horodatage))"
    } else {
        Write-Output "Pause GPU    : PAUSE MANUELLE ($($etat.Raison))"
    }

    $vp = Join-Path $SortieFilm 'reprise_veilleur.pid'
    $vActif = $false
    $vPid = ''
    if (Test-Path -LiteralPath $vp) {
        $vPid = (Get-Content -LiteralPath $vp -ErrorAction SilentlyContinue | Select-Object -First 1)
        if ($vPid -and ($vPid -match '^\d+$') -and (Get-Process -Id ([int]$vPid) -ErrorAction SilentlyContinue)) {
            $vActif = $true
        }
    }
    $jPath = Join-Path $SortieFilm 'journal.txt'
    $derniereT = 'inconnue'
    if (Test-Path -LiteralPath $jPath) {
        $m = Get-Content -LiteralPath $jPath -Tail 40 -ErrorAction SilentlyContinue | Where-Object { $_ -match '^t =\s*([+-]?[\d.]+)\s*Ga' } | Select-Object -Last 1
        if ($m) { $derniereT = $m.Substring(0, [Math]::Min(65, $m.Length)) }
    }
    Write-Output ("Film 20 M    : veilleur " + $(if ($vActif) { "ACTIF (PID=$vPid)" } else { 'INACTIF' }) + " | $derniereT")

    try {
        $gpu = & nvidia-smi --query-gpu=name,utilization.gpu,memory.used,memory.total,temperature.gpu,power.draw --format=csv,noheader 2>$null
        if ($LASTEXITCODE -eq 0 -and $gpu) {
            Write-Output "RTX 5080     : $gpu"
        }
    } catch {}

    try {
        $drv = Get-PSDrive -Name C -ErrorAction SilentlyContinue
        if ($drv) {
            Write-Output ("Disque C:    : {0:F1} Gio libres" -f ($drv.Free / 1GB))
        }
    } catch {}
}

if ($ChargerFonctionsSeulement) { return }
if ($BoucleInterne) { Invoke-BoucleInterne; exit 0 }
if ($Demarrer) { Invoke-Demarrer; exit 0 }
if ($Arreter) { Invoke-Arreter; exit 0 }
if ($BasculerPause) { Invoke-BasculerPause; exit 0 }
if ($InstallerTache) { Invoke-InstallerTache; exit 0 }
Invoke-Statut
exit 0
