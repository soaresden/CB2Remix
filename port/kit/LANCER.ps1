# Cool Boarders 2 PC : lanceur du kit (LANCER.bat appelle ce script).
# Trouve le disque du joueur (.chd, .cue, .iso, .bin) et son BIOS PlayStation, aide à les choisir s'il le faut,
# puis lance cb2native.exe. Rien n'est envoyé nulle part ; le choix du disque est retenu dans disque.txt.
# Usage : double-clic sur LANCER.bat, ou glisser un disque sur LANCER.bat.

param([string]$Disque = '', [switch]$Essai)   # -Essai : affiche ce qui serait fait, sans fenêtre ni lancement (tests)
$ErrorActionPreference = 'Stop'
$ici = Split-Path -Parent $MyInvocation.MyCommand.Path
$exe = Join-Path $ici 'cb2native.exe'
$memo = Join-Path $ici 'disque.txt'
Add-Type -AssemblyName System.Windows.Forms
[System.Windows.Forms.Application]::EnableVisualStyles()

function Dire([string]$texte, [string]$icone = 'Information') {
    if ($Essai) { Write-Host "MESSAGE ($icone) : $texte"; return }
    [void][System.Windows.Forms.MessageBox]::Show($texte, 'Cool Boarders 2 PC', 'OK', $icone)
}

function Ouvrir([string]$titre, [string]$filtre) {
    if ($Essai) { Write-Host "DIALOGUE FICHIER : $titre"; return $null }
    $d = New-Object System.Windows.Forms.OpenFileDialog
    $d.Title = $titre; $d.Filter = $filtre; $d.InitialDirectory = $ici
    if ($d.ShowDialog() -eq 'OK') { return $d.FileName }
    return $null
}

# liste de choix simple : renvoie l'élément choisi, '?' pour « Autre fichier… », $null si fermé
function Choisir([string]$texte, [string[]]$elements) {
    if ($Essai) { Write-Host "CHOIX : $texte"; $elements | ForEach-Object { Write-Host "  - $_" }; return $null }
    $f = New-Object System.Windows.Forms.Form
    $f.Text = 'Cool Boarders 2 PC'; $f.Width = 640; $f.Height = 360; $f.StartPosition = 'CenterScreen'
    $f.FormBorderStyle = 'FixedDialog'; $f.MaximizeBox = $false; $f.MinimizeBox = $false
    $l = New-Object System.Windows.Forms.Label
    $l.Text = $texte; $l.Left = 12; $l.Top = 12; $l.Width = 600; $l.Height = 36
    $b = New-Object System.Windows.Forms.ListBox
    $b.Left = 12; $b.Top = 52; $b.Width = 600; $b.Height = 200
    foreach ($e in $elements) { [void]$b.Items.Add($e) }
    $b.SelectedIndex = 0
    $ok = New-Object System.Windows.Forms.Button
    $ok.Text = 'Jouer'; $ok.Left = 412; $ok.Top = 270; $ok.Width = 96; $ok.DialogResult = 'OK'
    $autre = New-Object System.Windows.Forms.Button
    $autre.Text = 'Autre fichier...'; $autre.Left = 516; $autre.Top = 270; $autre.Width = 96; $autre.DialogResult = 'Retry'
    $b.Add_DoubleClick({ $f.DialogResult = 'OK'; $f.Close() })
    $f.Controls.AddRange(@($l, $b, $ok, $autre)); $f.AcceptButton = $ok
    $r = $f.ShowDialog()
    if ($r -eq 'OK') { return $elements[$b.SelectedIndex] }
    if ($r -eq 'Retry') { return '?' }
    return $null
}

try {
    if (-not (Test-Path $exe)) {
        Dire "cb2native.exe est introuvable à côté de LANCER.bat.`nDécompresse tout le zip dans un même dossier, puis relance." 'Error'; exit 1
    }

    # 1. le disque
    $filtreDisque = 'Disque Cool Boarders 2 (*.chd;*.cue;*.iso;*.bin)|*.chd;*.cue;*.iso;*.bin|Tous les fichiers (*.*)|*.*'
    if (-not $Disque) {
        $cands = @(); $m = ''
        if (Test-Path $memo) { $m = (Get-Content -LiteralPath $memo -Raw -Encoding UTF8).Trim(); if ($m -and (Test-Path -LiteralPath $m)) { $m = (Get-Item -LiteralPath $m).FullName; $cands += $m } else { $m = '' } }
        $tous = Get-ChildItem -LiteralPath $ici -File | Where-Object { $_.Extension -in '.chd', '.cue', '.iso', '.bin' }
        $cues = $tous | Where-Object Extension -eq '.cue' | ForEach-Object BaseName
        foreach ($t in $tous) {
            if ($t.Extension -eq '.bin' -and ($t.Length -le 1MB -or $t.BaseName -match '\(Track 0*([2-9]|\d\d+)\)' -or
                ($cues | Where-Object { $t.BaseName -like "$_*" }))) { continue }   # BIOS, piste audio, ou piste d'un .cue
            if ($cands -notcontains $t.FullName) { $cands += $t.FullName }
        }
        $retenu = @($cands | Select-Object -First $(if ($m -and $cands.Count -and $cands[0] -eq $m) { 1 } else { 0 }))
        $autres = @($cands | Where-Object { $retenu -notcontains $_ } | Sort-Object { if ($_ -match 'remix') { 0 } else { 1 } }, { $_ })
        $cands = @($retenu + $autres)   # le dernier disque joué, puis le Remix d'abord
        if ($cands.Count -eq 1) { $Disque = $cands[0] }
        elseif ($cands.Count -gt 1) {
            $c = Choisir 'Plusieurs disques trouvés. Lequel veux-tu lancer ?' $cands
            if ($null -eq $c) { exit 0 }
            if ($c -ne '?') { $Disque = $c }
        }
        if (-not $Disque) {
            if ($cands.Count -eq 0) {
                Dire "Aucun disque trouvé dans ce dossier.`n`nChoisis ton disque de Cool Boarders 2 (.chd, .cue, .iso ou .bin), PAL ou US, d'origine ou remixé.`nAstuce : pour le Remix, crée d'abord ton disque sur https://soaresden.github.io/Cb2Remix/remix/"
            }
            $Disque = Ouvrir 'Choisis ton disque Cool Boarders 2' $filtreDisque
            if (-not $Disque) { exit 0 }
        }
    }
    if (-not (Test-Path -LiteralPath $Disque)) { Dire "Disque introuvable :`n$Disque" 'Error'; exit 1 }
    $Disque = (Get-Item -LiteralPath $Disque).FullName
    if (-not $Essai) { Set-Content -LiteralPath $memo -Value $Disque -Encoding UTF8 }

    # 2. le BIOS (le portage ne peut pas le fournir : c'est celui de ta console)
    $noms = 'scph5502.bin', 'scph7502.bin', 'scph1002.bin', 'scph7002.bin', 'scph5552.bin', 'scph1001.bin', 'scph5501.bin', 'scph7001.bin', 'scph7501.bin', 'scph101.bin'
    $bios = $noms | Where-Object { (Test-Path -LiteralPath (Join-Path $ici $_)) -or (Test-Path -LiteralPath (Join-Path $ici "emu\sys\$_")) } | Select-Object -First 1
    if (-not $bios) {
        $us = $Disque -match 'USA|\(US\)|SCUS'
        Dire ("Il manque le BIOS PlayStation (il ne peut pas être fourni avec le jeu).`n`n" +
              "Choisis le fichier BIOS de ta console : " + $(if ($us) { 'scph1001.bin (américain) conseillé.' } else { 'scph5502.bin (européen) conseillé.' }) +
              "`nIl sera copié dans ce dossier, une fois pour toutes.")
        $b = Ouvrir 'Choisis ton BIOS PlayStation' 'BIOS PlayStation (*.bin)|*.bin|Tous les fichiers (*.*)|*.*'
        if (-not $b) { exit 0 }
        if ((Get-Item -LiteralPath $b).Length -ne 512KB) {
            Dire "Ce fichier ne ressemble pas à un BIOS PlayStation (il doit faire 512 Ko).`n$b" 'Warning'; exit 1
        }
        $nom = Split-Path -Leaf $b
        if ($noms -notcontains $nom.ToLower()) { $nom = $(if ($us) { 'scph1001.bin' } else { 'scph5502.bin' }) }
        Copy-Item -LiteralPath $b -Destination (Join-Path $ici $nom) -Force
    }

    # 3. jouer
    if ($Essai) { Write-Output "DISQUE : $Disque"; Write-Output "BIOS : $(if ($bios) { $bios } else { 'aucun' })"; Write-Output "LANCEMENT : $exe"; exit 0 }
    Start-Process -FilePath $exe -ArgumentList ('"' + $Disque + '"') -WorkingDirectory $ici
}
catch {
    Dire ("Le lancement a échoué :`n" + $_.Exception.Message) 'Error'; exit 1
}
