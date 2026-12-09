# Baut das Spiel im Release-Modus und packt ein Release-Paket nach dist\.
# Das Paket enthält nur das Programm, README.md und einen Starter, keine Spieldateien:
# Das Disc-Image wählt der Spieler beim ersten Start selbst.
param([string]$Version = (Get-Date -Format 'yyyy.MM.dd'))

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root

cmd /c tools\build.cmd release
if ($LASTEXITCODE -ne 0) { throw 'Build oder Tests fehlgeschlagen.' }

$name = "Garfield-PC-$Version"
$folder = Join-Path $root "dist\$name"
$zip = "$folder.zip"
New-Item -ItemType Directory -Force -Path $folder | Out-Null
Get-ChildItem -LiteralPath $folder -Force | Remove-Item -Recurse -Force
Copy-Item -LiteralPath (Join-Path $root 'build\release\apps\game\garfield.exe') -Destination $folder
Copy-Item -LiteralPath (Join-Path $root 'README.md') -Destination $folder
Set-Content -Encoding ascii -LiteralPath (Join-Path $folder 'Garfield.cmd') -Value @(
    '@echo off',
    'cd /d "%~dp0"',
    'start "" garfield.exe %*'
)

# Sicherheitsnetz: Nichts aus dem Disc-Abbild darf im Paket landen.
$forbidden = '\.(bin|cue|iso|pak|irx|vag|pss|rws|ape|lng|spc|cng|met)$|^(SLES_|SLUS_|SYSTEM\.CNF)'
$bad = Get-ChildItem -LiteralPath $folder -Recurse -File | Where-Object { $_.Name -match $forbidden }
if ($bad) { throw "Spieldateien im Paket: $($bad.Name -join ', ')" }

if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
Compress-Archive -Path (Join-Path $folder '*') -DestinationPath $zip
Write-Host ("Paket: {0} ({1} MB)" -f $zip, [math]::Round((Get-Item -LiteralPath $zip).Length / 1MB, 1))
