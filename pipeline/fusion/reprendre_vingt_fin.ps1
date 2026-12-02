<#
.SYNOPSIS
Gestionnaire sécurisé de reprise du film 20 M particules (C:\tmp\natif\vingt-fin, +6,074 -> +10,00 Ga).

.DESCRIPTION
Fournit quatre modes clairs :
  -Verifier   : contrôle en lecture seule (reprise.npz, film.json, marée, venv-cupy, espace disque >= 80 Go, pause, GPU).
  -Lancer     : lance la reprise détachée sans fenêtre avec veilleur anti-crash (carte.py, sauvegarde 14 Ma, pas rencontre 0,0625 Ma).
  -Basculer   : vérifie la fin à +10,00 Ga (et essai_film.exe si disponible) puis pointe donnees/pc/film_dossier.txt vers vingt-fin/film.
  -Pause      : pose C:/tmp/natif/pause_carte.txt pour rendre immédiatement la RTX 5080 à Marc.
  -Reprendre  : supprime C:/tmp/natif/pause_carte.txt pour autoriser la reprise automatique.

.EXAMPLE
pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Verifier
pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Lancer
pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Pause
pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Reprendre
pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Basculer
#>
[CmdletBinding()]
param(
    [switch]$Verifier,
    [switch]$Lancer,
    [switch]$Basculer,
    [switch]$Pause,
    [switch]$Reprendre,
    [switch]$ReparerSiCorrompu,
    [switch]$VeilleurInterne,
    [switch]$SansGpu,
    [string]$Sortie = 'C:\tmp\natif\vingt-fin',
    [string]$PythonExe = 'C:\tmp\venv-cupy\Scripts\python.exe',
    [string]$BashExe = 'C:\Program Files\Git\bin\bash.exe',
    [string]$PauseFichier = 'C:\tmp\natif\pause_carte.txt',
    [string]$EssaiFilmExe = '',
    [double]$MinLibreGo = 80.0,
    [double]$FinGa = 10.0,
    [int]$SauvegardeMa = 14,
    [double]$PasRencontreMa = 0.0625,
    [int]$MaxCrashsConsecutifs = 5,
    [int]$MaxJournalMo = 50,
    [bool]$ChangerCode = $true,
    [string]$RaisonPause = 'pause demandee par Marc'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$Ici = Split-Path -Parent $MyInvocation.MyCommand.Path
$Racine = [System.IO.Path]::GetFullPath((Join-Path $Ici '..\..'))
$PcDir = if ($env:UNIVERS_PC_DIR -and $env:UNIVERS_PC_DIR.Trim()) { $env:UNIVERS_PC_DIR.Trim() } else { Join-Path $Racine 'donnees\pc' }
$AvancementDir = Join-Path $PcDir 'avancement'
$MareeCsv = Join-Path $Racine 'pipeline\contraint\tables_raccord\ciel_reel\maree_ciel_reel.csv'
$CartePy = Join-Path $Ici 'carte.py'
$LanceurSh = Join-Path $Ici 'lancer_rencontre.sh'
$FilmDir = Join-Path $Sortie 'film'
$RepriseNpz = Join-Path $FilmDir 'reprise.npz'
$ReprisePrevNpz = Join-Path $FilmDir 'reprise.prev.npz'
$FilmJson = Join-Path $FilmDir 'film.json'
$CodeJson = Join-Path $FilmDir 'code.json'
$JournalTxt = Join-Path $Sortie 'journal.txt'
$LogVeilleur = Join-Path $Sortie 'reprise_phase4.log'
$PidVeilleur = Join-Path $Sortie 'reprise_veilleur.pid'

function Write-Journal([string]$Message) {
    $ligne = "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $Message"
    Write-Host $ligne
    if (Test-Path -LiteralPath $Sortie) {
        if ((Test-Path -LiteralPath $LogVeilleur) -and ((Get-Item -LiteralPath $LogVeilleur).Length -gt (5 * 1024 * 1024))) {
            Move-Item -LiteralPath $LogVeilleur -Destination "$LogVeilleur.prev" -Force
        }
        Add-Content -LiteralPath $LogVeilleur -Value $ligne -Encoding utf8
    }
}

function Invoke-RotationJournal {
    $seuilOctets = [int64]$MaxJournalMo * 1024 * 1024
    if ((Test-Path -LiteralPath $JournalTxt) -and ((Get-Item -LiteralPath $JournalTxt).Length -gt $seuilOctets)) {
        $prev = Join-Path $Sortie 'journal.prev.txt'
        Move-Item -LiteralPath $JournalTxt -Destination $prev -Force
        Write-Journal "Rotation de journal.txt (> ${MaxJournalMo} Mo) -> journal.prev.txt"
    }
}

function Write-AvancementSecurite([string]$Etat, [string]$Detail) {
    try {
        if (-not (Test-Path -LiteralPath $AvancementDir)) {
            New-Item -ItemType Directory -Path $AvancementDir -Force | Out-Null
        }
        $dst = Join-Path $AvancementDir 'groupe_local.txt'
        $tmp = "$dst.tmp"
        $ts = Get-Date -Format 'yyyy-MM-ddTHH:mm:ss'
        $contenu = @(
            'nom=Groupe local : cinq galaxies, du passe a la fusion'
            'fait=0'
            "total=$(Format-Invariant $FinGa)"
            'unite=milliards d annees'
            "debut=$ts"
            "maj=$ts"
            "etat=$Etat"
            "detail=$Detail"
        ) -join "`n"
        [System.IO.File]::WriteAllText($tmp, "$contenu`n", [System.Text.UTF8Encoding]::new($false))
        Move-Item -LiteralPath $tmp -Destination $dst -Force
    } catch {}
}

function Test-RepriseZipValide([string]$Chemin) {
    if (-not (Test-Path -LiteralPath $Chemin)) { return $false }
    $pyCmd = if (Test-Path -LiteralPath $PythonExe) { $PythonExe } else { 'python' }
    $pyCode = @'
import sys, zipfile, numpy as np
p = sys.argv[1]
if not zipfile.is_zipfile(p): sys.exit(1)
try:
    with np.load(p, allow_pickle=False) as z:
        assert {'t', 'pos', 'vel', 'm', 'eps'}.issubset(set(z.files))
        _ = float(z['t'])
        assert z['pos'].ndim == 2 and z['pos'].shape[1] == 3 and z['pos'].shape[0] > 0
except Exception:
    sys.exit(1)
sys.exit(0)
'@
    & $pyCmd -B -c $pyCode $Chemin *> $null
    return ($LASTEXITCODE -eq 0)
}

function Repair-RepriseSiCorrompu {
    if (Test-RepriseZipValide $RepriseNpz) {
        return $true
    }
    if (Test-RepriseZipValide $ReprisePrevNpz) {
        if (Test-Path -LiteralPath $RepriseNpz) {
            $corrupt = Join-Path $FilmDir ("reprise.corrompu.{0}.npz" -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
            Move-Item -LiteralPath $RepriseNpz -Destination $corrupt -Force
            Write-Journal "ALERTE reprise.npz corrompu archive -> $corrupt"
        }
        Copy-Item -LiteralPath $ReprisePrevNpz -Destination "$RepriseNpz.tmp" -Force
        Move-Item -LiteralPath "$RepriseNpz.tmp" -Destination $RepriseNpz -Force
        Write-Journal 'RECUPERATION : reprise.prev.npz restaure en reprise.npz.'
        return $true
    }
    Write-Journal 'ERREUR CRITIQUE : ni reprise.npz ni reprise.prev.npz ne sont valides.'
    return $false
}

function Invoke-Pause {
    $dir = Split-Path -Parent $PauseFichier
    if ($dir -and -not (Test-Path -LiteralPath $dir)) {
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
    }
    $tmp = "$PauseFichier.tmp"
    $contenu = "$(Get-Date -Format 'yyyy-MM-ddTHH:mm:ss') $RaisonPause`n"
    [System.IO.File]::WriteAllText($tmp, $contenu, [System.Text.UTF8Encoding]::new($false))
    Move-Item -LiteralPath $tmp -Destination $PauseFichier -Force
    Write-Output "OK pause GPU posee : $PauseFichier"
}

function Invoke-Reprendre {
    if (Test-Path -LiteralPath $PauseFichier) {
        Remove-Item -LiteralPath $PauseFichier -Force
        Write-Output "OK pause GPU levee : $PauseFichier supprime"
    } else {
        Write-Output "OK aucune pause GPU active ($PauseFichier absent)"
    }
}

function Test-Prerequis {
    param([switch]$SkipGpu)
    $ok = $true
    Write-Host "=== Verification reprise vingt-fin ($Sortie) ==="

    # 1. Python CuPy et Bash
    if (Test-Path -LiteralPath $PythonExe) {
        Write-Host "[OK] Python CuPy : $PythonExe"
    } else {
        Write-Host "[KO] Python CuPy introuvable : $PythonExe"
        $ok = $false
    }
    if (Test-Path -LiteralPath $BashExe) {
        Write-Host "[OK] Git Bash : $BashExe"
    } else {
        Write-Host "[KO] Git Bash introuvable : $BashExe"
        $ok = $false
    }

    # 2. Marée réelle
    if (Test-Path -LiteralPath $MareeCsv) {
        Write-Host "[OK] Maree : $MareeCsv"
    } else {
        Write-Host "[KO] Maree introuvable : $MareeCsv"
        $ok = $false
    }

    # 3. Espace disque >= 80 Go
    $racineVol = [System.IO.Path]::GetPathRoot([System.IO.Path]::GetFullPath($Sortie))
    $driveName = $racineVol.TrimEnd('\', ':')
    $drive = Get-PSDrive -Name $driveName -ErrorAction SilentlyContinue
    if ($drive) {
        $libreGo = [math]::Round($drive.Free / 1GB, 2)
        if ($libreGo -ge $MinLibreGo) {
            Write-Host "[OK] Espace disque ${driveName}: = $libreGo Gio libres (>= $MinLibreGo Go)"
        } else {
            Write-Host "[KO] Espace disque ${driveName}: = $libreGo Gio libres (< $MinLibreGo Go)"
            $ok = $false
        }
    } else {
        Write-Host "[KO] Volume disque illisible pour $Sortie"
        $ok = $false
    }

    # 4. Pause absente
    if (Test-Path -LiteralPath $PauseFichier) {
        Write-Host "[KO] Pause active : $PauseFichier present"
        $ok = $false
    } else {
        Write-Host "[OK] Aucune pause active ($PauseFichier absent)"
    }

    # 5. film.json et reprise.npz (verification approfondie Python/NumPy)
    if ((Test-Path -LiteralPath $FilmJson) -and (Test-Path -LiteralPath $RepriseNpz) -and (Test-Path -LiteralPath $PythonExe)) {
        $pyCheck = @'
import json, os, sys, numpy as np
film_json, reprise_npz, code_json = sys.argv[1], sys.argv[2], sys.argv[3]
d = json.load(open(film_json, encoding='utf-8'))
dates = d.get('dates', [])
assert d.get('version') == 3 and len(dates) > 0, 'film.json invalide'
attendues = {'t', 'pos', 'vel', 'm', 'eps', 'kind', 'gid', 'h_gaz', 'naissance', 'age0'}
with np.load(reprise_npz, allow_pickle=False) as z:
    manq = attendues - set(z.files)
    assert not manq, f'cles manquantes: {sorted(manq)}'
    t_rep = float(z['t'])
    n_part = int(z['pos'].shape[0])
    for k in ('pos', 'vel', 'm', 'eps', 'h_gaz'):
        bad = int(np.count_nonzero(~np.isfinite(z[k])))
        assert bad == 0, f'{k} contient {bad} valeurs non finies'
commit_film = json.load(open(code_json, encoding='utf-8')).get('commit', '?') if os.path.exists(code_json) else 'absent'
print(f'OK reprise.npz t=+{t_rep:.3f} Ga n={n_part:,d} film.json v3 ({len(dates)} dates, fin=+{dates[-1]["t"]:.3f} Ga) code={commit_film[:12]}')
'@
        $out = & $PythonExe -c $pyCheck $FilmJson $RepriseNpz $CodeJson 2>&1
        if ($LASTEXITCODE -eq 0) {
            Write-Host "[OK] $out"
        } else {
            Write-Host "[KO] Verification reprise.npz/film.json echouee : $out"
            $ok = $false
        }
    } else {
        Write-Host "[KO] film.json ou reprise.npz introuvable dans $FilmDir"
        $ok = $false
    }

    # 6. Disponibilité GPU (via carte.py)
    if (-not $SkipGpu) {
        $pyStat = if (Test-Path -LiteralPath $PythonExe) { $PythonExe } else { 'python' }
        $gpuOut = & $pyStat -B $CartePy --statut --fichier-pause $PauseFichier 2>&1
        if ($LASTEXITCODE -eq 0) {
            Write-Host "[OK] Carte graphique : $gpuOut"
        } else {
            Write-Host "[KO] Carte graphique occupee : $gpuOut"
            $ok = $false
        }
    } else {
        Write-Host "[INFO] Controle GPU ignore (-SansGpu)"
    }

    return $ok
}

function Format-Invariant([double]$Value) {
    return $Value.ToString('G', [System.Globalization.CultureInfo]::InvariantCulture)
}

function Invoke-VeilleurInterne {
    $env:UNIVERS_PYTHON = ($PythonExe -replace '\\', '/')
    $env:UNIVERS_FILM = '3'
    $env:UNIVERS_GAZ = '1'
    $env:UNIVERS_EFFICACITE = '0.0115'
    $env:UNIVERS_MAREE = ($MareeCsv -replace '\\', '/')
    $env:UNIVERS_FIN_GA = Format-Invariant $FinGa
    $env:UNIVERS_SAUVEGARDE_MA = [string]$SauvegardeMa
    $env:UNIVERS_PAS_RENCONTRE_MA = Format-Invariant $PasRencontreMa
    $env:UNIVERS_AVANCEMENT = ($AvancementDir -replace '\\', '/')
    $env:UNIVERS_PAUSE_FICHIER = ($PauseFichier -replace '\\', '/')
    $env:UNIVERS_CEDER = '1'
    if ($ChangerCode) {
        $env:UNIVERS_CHANGER_CODE = '1'
    }

    Set-Content -LiteralPath $PidVeilleur -Value $PID -Encoding ascii
    Write-Journal "Veilleur Phase 4 demarre (PID=$PID, sortie=$Sortie, fin=+$(Format-Invariant $FinGa) Ga, sauvegarde=${SauvegardeMa} Ma, pas_rencontre=$(Format-Invariant $PasRencontreMa) Ma)"

    $crashsConsecutifs = 0
    try {
        while ($true) {
            if ((Test-Path -LiteralPath $JournalTxt) -and (Select-String -LiteralPath $JournalTxt -Pattern 'film termin' -Quiet -ErrorAction SilentlyContinue)) {
                Write-Journal 'Film termine detecte dans journal.txt : arret propre du veilleur.'
                break
            }

            Invoke-RotationJournal

            $statut = & $PythonExe -B $CartePy --statut --fichier-pause $PauseFichier 2>&1
            if ($LASTEXITCODE -ne 0) {
                Write-Journal "Attente carte libre ($statut)..."
                Start-Sleep -Seconds 60
                continue
            }

            if (-not (Repair-RepriseSiCorrompu)) {
                Write-AvancementSecurite 'échec' 'Sauvegarde reprise.npz et reprise.prev.npz invalides : arret securite.'
                break
            }

            Remove-Item -LiteralPath (Join-Path $Sortie 'lanceur.pid') -ErrorAction SilentlyContinue
            Write-Journal "Carte libre : lancement de lancer_rencontre.sh $Sortie"
            $tDebut = Get-Date
            $lanceurPosix = ($LanceurSh -replace '\\', '/')
            $sortiePosix = ($Sortie -replace '\\', '/')
            & $BashExe $lanceurPosix $sortiePosix
            $code = $LASTEXITCODE
            $dureeS = ((Get-Date) - $tDebut).TotalSeconds

            if ($code -eq 0) {
                Write-Journal 'lancer_rencontre.sh termine avec code 0.'
                break
            }
            if ($code -eq 4) {
                Write-Journal 'ARRET code 4 : version de code refusee (verifier film/code.json ou UNIVERS_CHANGER_CODE=1).'
                Write-AvancementSecurite 'échec' 'Version de code refusee (code 4) : verifier film/code.json.'
                break
            }
            if ($code -eq 3) {
                $crashsConsecutifs = 0
                Write-Journal 'Retrait propre (code 3 : jeu/pause/VRAM). Nouvelle verification dans 60 s.'
                Start-Sleep -Seconds 60
                continue
            }

            if ($dureeS -gt 120) {
                $crashsConsecutifs = 1
            } else {
                $crashsConsecutifs++
            }
            if ($crashsConsecutifs -ge $MaxCrashsConsecutifs) {
                $msg = "Arret securite anti-boucle apres $crashsConsecutifs crashs consecutifs (dernier code=$code)."
                Write-Journal $msg
                Write-AvancementSecurite 'échec' $msg
                break
            }
            $attenteS = [int]([math]::Min(960, 60 * [math]::Pow(2, $crashsConsecutifs - 1)))
            Write-Journal "Arret inattendu (code $code, crash $crashsConsecutifs/$MaxCrashsConsecutifs). Backoff ${attenteS} s."
            Start-Sleep -Seconds $attenteS
        }
    } finally {
        Remove-Item -LiteralPath $PidVeilleur -ErrorAction SilentlyContinue
    }
}

function Invoke-Lancer {
    if (-not (Test-Prerequis -SkipGpu:$SansGpu)) {
        throw 'Verification prealable echouee : reprise non lancee.'
    }
    if (Test-Path -LiteralPath $PidVeilleur) {
        $oldPid = (Get-Content -LiteralPath $PidVeilleur -ErrorAction SilentlyContinue | Select-Object -First 1)
        if ($oldPid -and (Get-Process -Id ([int]$oldPid) -ErrorAction SilentlyContinue)) {
            Write-Output "Deja en cours (veilleur PID=$oldPid). Journal : $LogVeilleur"
            return
        }
    }

    $pwshExe = if (Get-Command pwsh -ErrorAction SilentlyContinue) { (Get-Command pwsh).Source } else { (Get-Command powershell).Source }
    $argList = @(
        '-NoProfile', '-NonInteractive', '-WindowStyle', 'Hidden',
        '-File', "`"$PSCommandPath`"",
        '-VeilleurInterne',
        '-Sortie', "`"$Sortie`"",
        '-PythonExe', "`"$PythonExe`"",
        '-BashExe', "`"$BashExe`"",
        '-PauseFichier', "`"$PauseFichier`"",
        '-FinGa', (Format-Invariant $FinGa),
        '-SauvegardeMa', $SauvegardeMa,
        '-PasRencontreMa', (Format-Invariant $PasRencontreMa)
    )
    if (-not $ChangerCode) {
        $argList += @('-ChangerCode', '0')
    }

    $procId = $null
    try {
        $cmdLine = "`"$pwshExe`" " + ($argList -join ' ')
        $startup = New-CimInstance -ClassName Win32_ProcessStartup -Namespace root/cimv2 -Property @{ ShowWindow = [uint16]0 } -ClientOnly
        $res = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{
            CommandLine = $cmdLine
            CurrentDirectory = $Racine
            ProcessStartupInformation = $startup
        }
        if ($res.ReturnValue -eq 0 -and $res.ProcessId) {
            $procId = [int]$res.ProcessId
        }
    } catch {
        $procId = $null
    }
    if (-not $procId) {
        $proc = Start-Process -FilePath $pwshExe -ArgumentList $argList -WindowStyle Hidden -PassThru
        $procId = $proc.Id
    }
    Write-Output "OK reprise detachee lancee sans fenetre (PID=$procId)"
    Write-Output "  Journal calcul   : $JournalTxt"
    Write-Output "  Journal veilleur : $LogVeilleur"
    Write-Output "  Avancement appli : $(Join-Path $AvancementDir 'groupe_local.txt')"
    Write-Output "  Pause 1 ligne    : pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Pause"
}

function Invoke-Basculer {
    if (-not (Test-Path -LiteralPath $FilmJson)) {
        throw "film.json introuvable : $FilmJson"
    }
    $pyFin = @'
import json, sys
d = json.load(open(sys.argv[1], encoding='utf-8'))
dates = d.get('dates', [])
fin = float(dates[-1]['t']) if dates else 0.0
print(f'{fin:.6f}')
sys.exit(0 if fin >= float(sys.argv[2]) - 0.01 else 1)
'@
    $pyCmd = if (Test-Path -LiteralPath $PythonExe) { $PythonExe } else { 'python' }
    $finVue = & $pyCmd -c $pyFin $FilmJson $FinGa 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "Le film n'a pas encore atteint +$FinGa Ga (derniere date : $finVue Ga). Bascule refusee."
    }
    Write-Output "[OK] film.json complet jusqu'a +$finVue Ga"

    $essai = $EssaiFilmExe
    if (-not $essai) {
        foreach ($cand in @(
            'C:\tmp\natif\build-phase4\essai_film.exe',
            'C:\tmp\natif\build-phase3\essai_film.exe',
            'C:\tmp\natif\build-controle\essai_film.exe'
        )) {
            if (Test-Path -LiteralPath $cand) { $essai = $cand; break }
        }
    }
    if ($essai -and (Test-Path -LiteralPath $essai)) {
        Write-Output "Controle integrite via $essai $FilmDir ..."
        & $essai $FilmDir
        if ($LASTEXITCODE -ne 0) {
            throw "essai_film.exe a echoue (code $LASTEXITCODE) : bascule annulee."
        }
        Write-Output "[OK] essai_film.exe PASSE"
    } else {
        Write-Output "[INFO] essai_film.exe non trouve (passez -EssaiFilmExe pour forcer le controle binaire)"
    }

    $pointeur = Join-Path $PcDir 'film_dossier.txt'
    if (Test-Path -LiteralPath $pointeur) {
        Copy-Item -LiteralPath $pointeur -Destination "$pointeur.bak" -Force
        Write-Output "[OK] Ancien pointeur sauvegarde dans $pointeur.bak"
    }
    $ciblePosix = ($FilmDir -replace '\\', '/')
    $tmp = "$pointeur.tmp"
    [System.IO.File]::WriteAllText($tmp, "$ciblePosix`n", [System.Text.UTF8Encoding]::new($false))
    Move-Item -LiteralPath $tmp -Destination $pointeur -Force
    Write-Output "[OK] $pointeur mis a jour -> $ciblePosix"
}

if ($VeilleurInterne) {
    Invoke-VeilleurInterne
    exit 0
}
if ($Pause) {
    Invoke-Pause
    exit 0
}
if ($Reprendre) {
    Invoke-Reprendre
    exit 0
}
if ($ReparerSiCorrompu) {
    $okRep = Repair-RepriseSiCorrompu
    exit $(if ($okRep) { 0 } else { 1 })
}
if ($Verifier) {
    $ok = Test-Prerequis -SkipGpu:$SansGpu
    exit $(if ($ok) { 0 } else { 1 })
}
if ($Lancer) {
    Invoke-Lancer
    exit 0
}
if ($Basculer) {
    Invoke-Basculer
    exit 0
}

Write-Output 'Usage : reprendre_vingt_fin.ps1 -Verifier | -Lancer | -Basculer | -Pause | -Reprendre'
exit 2
