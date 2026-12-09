# Garfield Recomp

Recompilation-Projekt zu *Garfield* (PS2, Europa, `SLES_528.43`, RenderWare 3.5).

- Analyse von ELF und Archivformaten: [ANALYSIS.md](ANALYSIS.md)
- CD-Image nach `extracted/` entpacken: `python tools/extract_cd.py`
- PAK-Archive nach `extracted_pak/` entpacken: `python tools/unpack_pak.py`

## C++-Projekt

- Bauen und testen: `tools\build.cmd` (oder `tools\build.cmd release`)
- Release-Paket (ohne Spieldateien): `tools\package.ps1` baut, testet und packt nach `dist\`
- Spielen: `Spielen.cmd` (startet `build\release\apps\game\garfield.exe`; Optionen oben in `apps/game/main.cpp`,
  `--screenshot` mit `--screen` rendert Menüs ohne Fenster; `arcade`, `arcadeend`, `arcadescores`, `arcademodels`, `video` und `video:intro`
  zeigen Minispiel und Filme). Stand und Lücken: [ROADMAP.md](ROADMAP.md)
- `README.md` ist englisch und richtet sich an Spieler, die übrige Doku ist deutsch
- Level aus den Originaldaten prüfen: `build\release\apps\inspect\garfield_inspect.exe extracted\DATA`
  (spielt die Welt durch und dauert zwei bis drei Minuten)
- 3D-Betrachter (aus dem Projektordner starten): `build\release\apps\viewer\garfield_viewer.exe`
  Steuerung steht beim Start in der Konsole, Optionen oben in `apps/viewer/main.cpp`.
  `G` oder `--walk` wechselt in den Laufmodus mit Kollision, `E` bedient dort Türen, Stangen, Schubladen
  und das Gefrierfach, `L` (oder `--unlocked`) schließt alle Türen auf, `T` wechselt zwischen Verfolgerkamera
  und Ich-Ansicht, `U` (oder `--mute`) schaltet den Ton ab, `F5`/`F9` speichern und laden.
  Bildschirmfotos zeigen Spielinhalte und gehören nicht ins Repository.

| Ordner | Inhalt | Darf abhängen von |
|---|---|---|
| `src/core` | Mathematik, Byte-Leser, Dateizugriff | Standardbibliothek |
| `src/formats` | PAK, `.bin`-Mesh, `.ape`, RenderWare (`.rws`), VAG-Ton, Sprachdateien, Texte, Menüschrift, ISO 9660 | `core` |
| `src/world` | Level-Katalog, Level mit eigener Arena und Root-Transform, Objektmodelle, Portale, Kollision, Laufen, Türen, Schlösser, Klettern, Sammelgegenstände, Aufräum-Aufgaben, Bewegliches, Spielstand, Stellvertreter-Kulisse und die animierten Figuren | `formats`, `core` |
| `src/game` | Spielregeln rund um die Welt: Sitzung, Menüs, Einstellungen, Sprachen, Aufgaben, Puzzle, Zeiten, Eingabe-Abbildung; ohne Windows | `world`, `formats`, `core` |
| `src/render` | Kamera, zeichenfertige Geometrie und 2D-Overlay, ohne Grafik-API | `world`, `formats`, `core` |
| `apps/common` | Windows-Plattform: Direct3D-11-Renderer, XAudio2, Laufmodus, Figuren | alles aus `src` |
| `apps/game`, `apps/viewer`, `apps/inspect` | Spiel mit Launcher, Level-Betrachter, Probelauf | `apps/common`, alles aus `src` |
| `tests` | Unit-Tests, nur mit selbst erzeugten Daten | alles aus `src` |

Compiler-Warnungen gelten als Fehler. Neue Koordinaten-Quellen werden in `world::Level` durch den
Root-Transform geführt und bekommen einen Test.

## Verbindliche Leitlinien

Diese drei Regeln gelten für alle weiteren Schritte.

### 1. Qualität vor Geschwindigkeit

Saubere, modulare C++-Architektur. Keine „Quick & Dirty“-Hacks und keine Speedrun-Abkürzungen.

### 2. Speicher- und Koordinaten-Trennung für „Open Doors“

- Level-Allokatoren vom starren 32-MB-Adressraum der PS2 (`0x00100000`–`0x02000000`) entkoppeln.
- Räume nicht per Dirty-Offset verschieben, sondern sauber über Root-Nodes (`RwFrame`) verwalten,
  einschließlich Kollisionen (BSP) und Triggern.
- Eine Raum-Transformation darf sich nicht auf `RwFrame`/BSP beschränken. Sie muss **alle** Koordinaten-Quellen
  eines Raums einheitlich umfassen, darunter `.ape`-Positionen und `cmesh.bin`-Meshes.
  Welche Quellen es gibt, steht in [WORLD_ARCHITECTURE.md](WORLD_ARCHITECTURE.md).

### 3. Copyright-Schutz

Niemals Original-Spieldateien in Git einchecken: `*.bin`, `*.cue`, `*.iso`, `*.pak`, `SLES_*`, `SYSTEM.CNF`,
`*.irx` sowie die Ordner `extracted/` und `extracted_pak/`. Die [.gitignore](.gitignore) muss das jederzeit sicherstellen.
