# Analyse: Garfield (Europe) – PS2, SLES-52843

Grundlage: `Garfield (Europe) (En,Fr,De,Es,It,Nl).bin` (273.016 Sektoren, MODE2/2352), entpackt mit
`python tools/extract_cd.py`. Ergebnis: **266 Dateien, 558.467.278 Byte**, ausschließlich Form-1-Sektoren.

Angaben mit „≈“ oder „Vermutung“ sind aus Heuristiken abgeleitet, alles andere ist direkt aus den Dateien gelesen.

## 1. Überblick

| Punkt | Ergebnis |
|---|---|
| Haupt-ELF | `SLES_528.43` (3.226.712 Byte) |
| SHA-1 | `af58f6b1f0b583bdbe998f4f3bd0d7f590fcb4af` |
| Engine | RenderWare **3.5.0.0** |
| Compiler | Metrowerks `MW MIPS C Compiler (2.4.1.01)`, C++ |
| Sony-SDK | 2.8.0 (`PsIIlib… 2800`: kernl, graph, dma, ipu, sdr, cdvd, pad, mc) |
| Debug-Symbole | **keine** |
| Code | ≈ 2,30 MB EE-Maschinencode |
| Archive | 14 `.PAK`-Dateien, Format vollständig entschlüsselt, unkomprimiert |

`SYSTEM.CNF`:

```
BOOT2 = cdrom0:\SLES_528.43;1
VER = 1.03
VMODE = PAL
```

## 2. ELF-Header

| Feld | Wert |
|---|---|
| Klasse / Datenformat | ELF32, Little Endian |
| Typ / Maschine | `ET_EXEC`, MIPS (8) |
| Flags | `0x20924000` (R5900, EABI64) |
| Entry Point | `0x00201728` |
| Program Header | 3 |
| Section Header | 9 (ab Offset `0x313AF0`) |

Nur ein Segment hat Inhalt:

| Segment | Datei-Offset | VAddr | filesz | memsz |
|---|---|---|---|---|
| LOAD 0 | `0xA0` | `0x00100000` | 0 | 0 |
| **LOAD 1** | `0x100` | `0x00200000` | `0x313980` (3.225.984) | `0x44B900` (4.503.808) |
| LOAD 2 | `0x313A80` | `0x0064B900` | 0 | 0 |

Umrechnung: `VAddr = Datei-Offset - 0x100 + 0x200000`.

## 3. Sektionen

**Die ELF enthält keine benannten `.text`/`.rodata`/`.data`/`.bss`/`.sbss`-Sektionen.** Der Linker hat alles in
eine namenlose Sektion (RWX) gelegt. Benannt sind nur `.shstrtab`, `.strtab`, `.symtab` (beide leer),
`.comment` und `.reginfo`.

Die folgende Aufteilung ist rekonstruiert aus dem Startcode (`crt0`), dem `gp`-Wert `0x0051AD70` (`.reginfo`),
`gp`-relativen Zugriffen, der Verteilung von `jal`/`jr $ra` und der Konstruktor-Tabelle.

| Bereich (VAddr) | Größe (Byte) | Inhalt | Sicherheit |
|---|---:|---|---|
| `0x200000`–`0x42B520` | 2.274.592 | **`.text`** (Spiel, RenderWare, Sony-Libs) | ≈ |
| `0x42B520`–`0x463AE8` | ≈ 230.000 | VU-Mikrocode (RenderWare-Pipelines) | Vermutung |
| `0x463AE8`–`0x465080` | ≈ 5.500 | kleiner Code-Block für den EE-Kernel (Adressen `0x8007xxxx`) | Vermutung |
| `0x465080`–`0x504A00` | ≈ 653.000 | `.data` / `.rodata` (Tabellen, Strings) | ≈ |
| `0x504A00`–`0x50B220` | 26.656 | statische C++-Initialisierer (188 Funktionen) | ≈ |
| `0x50B220`–`0x512D80` | 31.584 | Konstruktor-Tabelle (188 Einträge), weitere Daten | ≈ |
| `0x512D80`–`0x513980` | 3.072 | `.sdata` | ≈ |
| `0x513980`–`0x64B900` | **1.277.824** | `.sbss` + `.bss` (von `crt0` genullt) | gesichert |
| davon `0x513980`–`≈0x514580` | ≈ 3.072 | `.sbss` | ≈ |
| davon `≈0x514580`–`0x64B900` | ≈ 1.274.752 | `.bss` | ≈ |

Weitere Werte aus `crt0`: Stack `0x01FD0000`, Größe `0x30000` (192 KB).

`.rodata` und `.data` lassen sich ohne Linker-Map nicht sauber trennen.

## 4. Symbole und Funktionsnamen

- `.symtab` und `.strtab` sind als Header vorhanden, aber **0 Byte groß** (gestrippt).
- Funktionszahl: 5.627 Stack-Prologe, 7.648 `jr $ra`, 3.558 verschiedene `jal`-Ziele. Das sind Näherungen,
  grob **5.500–7.500 Funktionen**.
- Namen sind nur indirekt über Meldungstexte erhalten:
  - `AI_Man::SendGameMsg`, `AI_Man::SendEngineMsg`
  - 71 verschiedene `SOUND_*`-Namen (Sony MultiStream, z. B. `SOUND_LoadFile`, `SOUND_PlayStream`)
  - `MCFUNC_*` (Memory-Card)
  - RenderWare-Asserts: `RwMatrixInvert`, `CameraBeginUpdate`, `RwV3dNormalize`
- Erhaltene Quellpfade stammen nur aus RenderWare (`C:/daily/rwsdk/src/…`).

Da RenderWare 3.5 und die Sony-Libs statisch gelinkt sind, lassen sich viele Funktionen voraussichtlich per
Signaturabgleich benennen (z. B. in Ghidra).

## 5. Wichtige Strings

### RenderWare

Im ELF steht kein Versionstext. Die Version stammt aus den Assets: **alle 1.145 `.rws`-Einträge** tragen die
Library-ID `0x1400FFFF` (= 3.5.0.0) und beginnen mit Chunk-Typ `0x24` (TOC).

### Räume in Jons Haus

Raumnamen im ELF (ab VAddr `≈0x474D20`):
`Basement`, `Lounge`, `Kitchen`, `Hall`, `UtilityRoom`, `Garage`, `Garden`, `GamesRoom`, `Bathroom`,
`Landing`, `MasterBedroom`, `SmallBedroom`, `Attic`, `GreenHouse`.

Zuordnung zu den Archiven (aus den Pfaden neben dem jeweiligen Ladecode):

| Archiv | Räume / Inhalt |
|---|---|
| `ground.pak` | `groundfl/`, `kitchen/`, `lounge/`, `utility/`, `hallway/` |
| `first.pak` | `landing/`, `master/`, `bathroom/`, `smallbed/` |
| `basement.pak` | Keller |
| `attic.pak` | Dachboden |
| `garden.pak` | Garten |
| `garage.pak` | Garage |
| `games.pak` | Spielzimmer |
| `Den.pak` | Arbeits-/Hobbyzimmer („Den“) |

### Spiellogik

- Objekt-/KI-Typen: `AI_PLAYER`, `AI_DOOR`, `AI_COLLECT`, `AI_PORTAL`, `AI_CHEST`, `AI_PUSH`, `AI_CLIMBPOST`,
  `AI_JIGSAWPIECE`, `AI_WALKSPIDER` u. a.
- Spielerzustände: `Idle`, `WalkRun`, `Jump`, `FreeFall`, `Kick`, `Knockback`, `VacuumStart`,
  `ClimbPostStart`, `PushStart`, `UnlockDoor`, `Celebrate` u. a.

### Lade-Routinen

Ermittelt über Code-Referenzen auf die Pfad-Strings. „Funktion ≈“ ist das nächste `jal`-Ziel davor und damit
ein guter, aber nicht garantierter Funktionsanfang.

| Funktion ≈ | Referenziert |
|---|---|
| `0x240F00` | `Error: Failed to initialise hardware / engine / gameplay` (Hauptinitialisierung) |
| `0x2450A0` | IOP-Module `SIO2MAN` … `RTFSSIOP.IRX` |
| `0x245260` | `IOPRP280.IMG` |
| `0x23F100`, `0x23FCA0` | Pfadpräfix `GRA:` (Auflösung virtueller Asset-Pfade, Vermutung) |
| `0x34FA60`, `0x39E4F0` | `./data/startup.pak` |
| `0x35B620`, `0x35B830` | `./data/pre_mesh.pak` |
| `0x356FB0`, `0x3572A0` | `cdrom0:\DATA\AUDIO\`, `SPEECH\*.BIN` (Sprachauswahl) |
| `0x359C90`, `0x359F00` | `cdrom0:/data/fmv/%s;1` (Videos) |
| `0x377240` | `./data/basement.pak` |
| `0x377740` | `./data/ground.pak`, `./data/first.pak` |
| `0x378070` | `./data/attic.pak` |
| `0x3782F0` | `./data/jigsaw.pak` |
| `0x37E4B0` | `./data/vidgame.pak` |
| `0x3C1960`, `0x3CE530` | `./data/frontend.pak` |
| `0x3F9930` | `./data/garden.pak` |
| `0x40E1B0` | `./data/garage.pak`, `./data/games.pak` |
| `0x40F1D0` | Memory-Card-Icons `view/copy/del.ico` |
| `0x426CD0` | `./data/Den.pak` |

Auffällig:

- Der Code verlangt z. B. `GRA:cmesh.ase`, im Archiv liegt `cmesh.bin`. Vermutung: `.ase` wird beim Laden auf
  die vorkompilierte `.bin` umgeleitet.
- Entwicklerreste: `host0:/usr/local/sce/iop/modules/…`, `./data/viewer/world.rws` (nicht auf der Disc).

## 6. Archive

### 6.1 PAK-Format

Alle Werte Little Endian.

```
Header (12 Byte)
  0x00  char[4]  "PACK"
  0x04  u32      Offset der Dateitabelle (absolut)
  0x08  u32      Anzahl Einträge

Dateidaten ab 0x0C

Dateitabelle (am Dateiende, 64 Byte je Eintrag)
  0x00  char[52] Name, NUL-terminiert, relativ, mit "/"
                 (nach dem NUL stehen teils Reste, ignorieren)
  0x34  u32      Offset
  0x38  u32      Größe
  0x3C  u32      Größe (zweite Angabe, immer identisch)
```

Bei allen 14 Archiven geprüft: Die Tabelle endet exakt am Dateiende, und jeder Folge-Offset (sowie der
Tabellen-Offset) ist `(Ende_Vorgänger + 16) & ~7`, also 9–16 Füllbytes. Keine Kompression des Containers.

### 6.2 Archivübersicht

| Archiv | Größe (Byte) | Einträge | Tabellen-Offset |
|---|---:|---:|---|
| ATTIC.PAK | 30.573.184 | 128 | `0x1D26280` |
| BASEMENT.PAK | 27.107.632 | 99 | `0x19D8870` |
| DEN.PAK | 22.837.832 | 94 | `0x15C62C8` |
| FIRST.PAK | 34.389.600 | 227 | `0x20C85A0` |
| FRONTEND.PAK | 6.280.936 | 87 | `0x5FC128` |
| GAMES.PAK | 24.568.928 | 118 | `0x176C6E0` |
| GARAGE.PAK | 22.684.472 | 82 | `0x15A0EB8` |
| GARDEN.PAK | 36.848.880 | 159 | `0x2321D30` |
| GROUND.PAK | 31.493.152 | 236 | `0x1E05120` |
| JIGSAW.PAK | 2.565.448 | 36 | `0x271C48` |
| LOAD.PAK | 126.704 | 2 | `0x1EE70` |
| PRE_MESH.PAK | 1.043.696 | 24 | `0xFE6F0` |
| STARTUP.PAK | 1.913.344 | 172 | `0x1D0700` |
| VIDGAME.PAK | 5.895.392 | 40 | `0x59EAE0` |
| **Summe** | | **1.504** | |

### 6.3 Inhalte nach Dateityp

| Endung | Anzahl | Format |
|---|---:|---|
| `.rws` | 1.145 | RenderWare-Stream 3.5 (≈ 239 MB) |
| `.png` | 245 | PNG |
| `.ape` | 40 | Klartext-Objektdefinitionen (z. B. `COLLECTABLE`, `POS …`) |
| `.cng` | 24 | Zeichensatzdaten (Vermutung, liegt unter `fonts/cng/`) |
| `.bin` | 16 | Kollisions-/Kamera-Meshes, Format in [WORLD_ARCHITECTURE.md](WORLD_ARCHITECTURE.md) |
| `.lng` | 12 | Sprachtexte, UTF-16LE |
| `.spc` | 12 | Binär, zu den Sprachdateien gehörig (Zweck offen) |
| `.ico` | 3 | PS2-Memory-Card-Icons |
| `.adf` | 2 | Namensliste von PNGs (Texturverzeichnis) |
| `.bmp` | 2 | Bitmap-Fonts |
| `.txt` | 2 | Klartext-Definitionen (z. B. `COLLECT_DEF`) |
| `.met` | 1 | RenderWare-Font-Metrik (`METRICS1`) |

### 6.4 Sonstige Daten außerhalb der PAKs

| Pfad | Magic | Inhalt |
|---|---|---|
| `DATA/AUDIO/MUSIC`, `SFX1`–`SFX9` | `VAGp` | Sony-ADPCM, Header big-endian (Version 4) |
| `DATA/AUDIO/SPEECH/*.BIN` | `VAGp` | aneinandergehängte VAGs, je auf 2.048 Byte ausgerichtet, ohne eigene Tabelle. `SPEECH.BIN` 505 Clips, DE/FR/IT/ES je 57 |
| `DATA/FMV/*.PSS` | `00 00 01 BA` | MPEG-2-Programmstrom |
| `IOP/*.IRX` | ELF | IOP-Module |
| `IOP/IOPRP280.IMG` | `RESET`/`ROMDIR` | IOP-Reboot-Image |
| `DATA/CD.PNG`, `DATA/WSLOAD.PNG` | PNG | Ladebilder |

Die Zuordnung der Clips zu Namen (`0100.vag` …) ist im ELF als Liste hinterlegt.

## 7. Nächste Schritte

1. Erledigt: `tools/unpack_pak.py` entpackt nach `extracted_pak/` (13 Einträge sind bytegleiche Duplikate).
2. ELF in Ghidra (mit R5900-/Emotion-Engine-Erweiterung) laden, Basis `0x200000`, `gp = 0x51AD70`.
3. RenderWare- und SDK-Signaturen anwenden, danach die Ladefunktionen aus Abschnitt 5 benennen.

## Anhang: Alle extrahierten Dateien

| Datei | Größe (Byte) |
|---|---:|
| DATA/ATTIC.PAK | 30.573.184 |
| DATA/AUDIO/MUSIC/ATTIC.VAG | 756.128 |
| DATA/AUDIO/MUSIC/BASE.VAG | 769.808 |
| DATA/AUDIO/MUSIC/CUBE.VAG | 352.864 |
| DATA/AUDIO/MUSIC/FF.VAG | 746.768 |
| DATA/AUDIO/MUSIC/GAMES.VAG | 352.864 |
| DATA/AUDIO/MUSIC/GARDEN.VAG | 725.568 |
| DATA/AUDIO/MUSIC/GF.VAG | 786.320 |
| DATA/AUDIO/MUSIC/JINGLE1.VAG | 61.104 |
| DATA/AUDIO/MUSIC/JINGLE2.VAG | 57.472 |
| DATA/AUDIO/MUSIC/JINGLE3.VAG | 32.608 |
| DATA/AUDIO/MUSIC/JINGLE4.VAG | 50.080 |
| DATA/AUDIO/MUSIC/JINGLE5.VAG | 46.224 |
| DATA/AUDIO/MUSIC/JINGLE6.VAG | 60.560 |
| DATA/AUDIO/MUSIC/JINGLE7.VAG | 65.808 |
| DATA/AUDIO/MUSIC/MENU.VAG | 756.064 |
| DATA/AUDIO/MUSIC/PUZZLE.VAG | 453.568 |
| DATA/AUDIO/MUSIC/VIDEO.VAG | 403.280 |
| DATA/AUDIO/SFX1/SFX_1.VAG | 1.952 |
| DATA/AUDIO/SFX1/SFX_10.VAG | 2.384 |
| DATA/AUDIO/SFX1/SFX_11.VAG | 1.616 |
| DATA/AUDIO/SFX1/SFX_12.VAG | 3.280 |
| DATA/AUDIO/SFX1/SFX_13.VAG | 2.608 |
| DATA/AUDIO/SFX1/SFX_14.VAG | 3.840 |
| DATA/AUDIO/SFX1/SFX_15.VAG | 3.088 |
| DATA/AUDIO/SFX1/SFX_16.VAG | 2.640 |
| DATA/AUDIO/SFX1/SFX_17.VAG | 3.040 |
| DATA/AUDIO/SFX1/SFX_18.VAG | 3.312 |
| DATA/AUDIO/SFX1/SFX_19.VAG | 2.336 |
| DATA/AUDIO/SFX1/SFX_2.VAG | 3.712 |
| DATA/AUDIO/SFX1/SFX_20.VAG | 960 |
| DATA/AUDIO/SFX1/SFX_21.VAG | 2.176 |
| DATA/AUDIO/SFX1/SFX_22.VAG | 3.696 |
| DATA/AUDIO/SFX1/SFX_23.VAG | 2.320 |
| DATA/AUDIO/SFX1/SFX_24.VAG | 2.688 |
| DATA/AUDIO/SFX1/SFX_25.VAG | 5.648 |
| DATA/AUDIO/SFX1/SFX_26.VAG | 5.056 |
| DATA/AUDIO/SFX1/SFX_27.VAG | 6.304 |
| DATA/AUDIO/SFX1/SFX_28.VAG | 1.904 |
| DATA/AUDIO/SFX1/SFX_3.VAG | 4.624 |
| DATA/AUDIO/SFX1/SFX_4.VAG | 4.464 |
| DATA/AUDIO/SFX1/SFX_5.VAG | 4.080 |
| DATA/AUDIO/SFX1/SFX_6.VAG | 9.968 |
| DATA/AUDIO/SFX1/SFX_7.VAG | 4.944 |
| DATA/AUDIO/SFX1/SFX_8.VAG | 6.896 |
| DATA/AUDIO/SFX1/SFX_9.VAG | 2.064 |
| DATA/AUDIO/SFX2/SFX_29.VAG | 1.968 |
| DATA/AUDIO/SFX2/SFX_30.VAG | 1.136 |
| DATA/AUDIO/SFX2/SFX_31.VAG | 3.536 |
| DATA/AUDIO/SFX2/SFX_32.VAG | 4.672 |
| DATA/AUDIO/SFX2/SFX_33.VAG | 4.688 |
| DATA/AUDIO/SFX2/SFX_34.VAG | 1.648 |
| DATA/AUDIO/SFX2/SFX_35.VAG | 304 |
| DATA/AUDIO/SFX2/SFX_36.VAG | 1.072 |
| DATA/AUDIO/SFX2/SFX_37.VAG | 6.560 |
| DATA/AUDIO/SFX2/SFX_38.VAG | 4.432 |
| DATA/AUDIO/SFX2/SFX_39.VAG | 6.800 |
| DATA/AUDIO/SFX2/SFX_40.VAG | 6.976 |
| DATA/AUDIO/SFX2/SFX_41.VAG | 4.208 |
| DATA/AUDIO/SFX2/SFX_42.VAG | 6.912 |
| DATA/AUDIO/SFX2/SFX_43.VAG | 12.688 |
| DATA/AUDIO/SFX2/SFX_44.VAG | 12.688 |
| DATA/AUDIO/SFX2/SFX_45.VAG | 12.688 |
| DATA/AUDIO/SFX2/SFX_46.VAG | 928 |
| DATA/AUDIO/SFX2/SFX_47.VAG | 1.024 |
| DATA/AUDIO/SFX2/SFX_48.VAG | 752 |
| DATA/AUDIO/SFX2/SFX_49.VAG | 1.088 |
| DATA/AUDIO/SFX2/SFX_50.VAG | 832 |
| DATA/AUDIO/SFX2/SFX_51.VAG | 720 |
| DATA/AUDIO/SFX2/SFX_52.VAG | 2.128 |
| DATA/AUDIO/SFX2/SFX_53.VAG | 2.112 |
| DATA/AUDIO/SFX2/SFX_54.VAG | 1.664 |
| DATA/AUDIO/SFX2/SFX_55.VAG | 1.376 |
| DATA/AUDIO/SFX3/SFX_56.VAG | 528 |
| DATA/AUDIO/SFX3/SFX_57.VAG | 1.424 |
| DATA/AUDIO/SFX3/SFX_58.VAG | 1.328 |
| DATA/AUDIO/SFX3/SFX_59.VAG | 768 |
| DATA/AUDIO/SFX3/SFX_60.VAG | 1.664 |
| DATA/AUDIO/SFX3/SFX_61.VAG | 2.000 |
| DATA/AUDIO/SFX3/SFX_62.VAG | 1.488 |
| DATA/AUDIO/SFX3/SFX_63.VAG | 1.200 |
| DATA/AUDIO/SFX3/SFX_64.VAG | 1.104 |
| DATA/AUDIO/SFX3/SFX_65.VAG | 15.216 |
| DATA/AUDIO/SFX3/SFX_66.VAG | 12.800 |
| DATA/AUDIO/SFX3/SFX_67.VAG | 15.424 |
| DATA/AUDIO/SFX3/SFX_68.VAG | 26.528 |
| DATA/AUDIO/SFX3/SFX_69.VAG | 37.216 |
| DATA/AUDIO/SFX3/SFX_70.VAG | 50.560 |
| DATA/AUDIO/SFX3/SFX_71.VAG | 18.992 |
| DATA/AUDIO/SFX3/SFX_72.VAG | 13.312 |
| DATA/AUDIO/SFX3/SFX_73.VAG | 18.992 |
| DATA/AUDIO/SFX3/SFX_74.VAG | 22.144 |
| DATA/AUDIO/SFX3/SFX_75.VAG | 22.144 |
| DATA/AUDIO/SFX3/SFX_76.VAG | 22.144 |
| DATA/AUDIO/SFX4/SFX_77.VAG | 2.816 |
| DATA/AUDIO/SFX4/SFX_78.VAG | 6.992 |
| DATA/AUDIO/SFX4/SFX_79.VAG | 11.744 |
| DATA/AUDIO/SFX4/SFX_80.VAG | 18.448 |
| DATA/AUDIO/SFX4/SFX_81.VAG | 18.992 |
| DATA/AUDIO/SFX4/SFX_82.VAG | 18.992 |
| DATA/AUDIO/SFX4/SFX_83.VAG | 18.992 |
| DATA/AUDIO/SFX4/SFX_84.VAG | 4.208 |
| DATA/AUDIO/SFX4/SFX_85.VAG | 11.168 |
| DATA/AUDIO/SFX4/SFX_86.VAG | 7.920 |
| DATA/AUDIO/SFX4/SFX_87.VAG | 31.824 |
| DATA/AUDIO/SFX4/SFX_88.VAG | 29.632 |
| DATA/AUDIO/SFX4/SFX_89.VAG | 18.688 |
| DATA/AUDIO/SFX4/SFX_90.VAG | 35.152 |
| DATA/AUDIO/SFX4/SFX_91.VAG | 30.368 |
| DATA/AUDIO/SFX4/SFX_92.VAG | 25.872 |
| DATA/AUDIO/SFX4/SFX_93.VAG | 20.368 |
| DATA/AUDIO/SFX4/SFX_94.VAG | 21.312 |
| DATA/AUDIO/SFX4/SFX_95.VAG | 26.976 |
| DATA/AUDIO/SFX4/SFX_96.VAG | 5.696 |
| DATA/AUDIO/SFX4/SFX_97.VAG | 8.016 |
| DATA/AUDIO/SFX5/SFX_100.VAG | 6.112 |
| DATA/AUDIO/SFX5/SFX_101.VAG | 5.792 |
| DATA/AUDIO/SFX5/SFX_102.VAG | 7.888 |
| DATA/AUDIO/SFX5/SFX_103.VAG | 5.408 |
| DATA/AUDIO/SFX5/SFX_104.VAG | 4.928 |
| DATA/AUDIO/SFX5/SFX_105.VAG | 6.768 |
| DATA/AUDIO/SFX5/SFX_106.VAG | 15.008 |
| DATA/AUDIO/SFX5/SFX_107.VAG | 79.120 |
| DATA/AUDIO/SFX5/SFX_108.VAG | 15.632 |
| DATA/AUDIO/SFX5/SFX_109.VAG | 26.128 |
| DATA/AUDIO/SFX5/SFX_110.VAG | 44.272 |
| DATA/AUDIO/SFX5/SFX_111.VAG | 23.952 |
| DATA/AUDIO/SFX5/SFX_112.VAG | 38.304 |
| DATA/AUDIO/SFX5/SFX_113.VAG | 20.592 |
| DATA/AUDIO/SFX5/SFX_114.VAG | 19.648 |
| DATA/AUDIO/SFX5/SFX_115.VAG | 6.320 |
| DATA/AUDIO/SFX5/SFX_116.VAG | 6.128 |
| DATA/AUDIO/SFX5/SFX_117.VAG | 960 |
| DATA/AUDIO/SFX5/SFX_118.VAG | 960 |
| DATA/AUDIO/SFX5/SFX_97.VAG | 960 |
| DATA/AUDIO/SFX5/SFX_98.VAG | 7.104 |
| DATA/AUDIO/SFX5/SFX_99.VAG | 4.928 |
| DATA/AUDIO/SFX6/SFX_118.VAG | 960 |
| DATA/AUDIO/SFX6/SFX_119.VAG | 960 |
| DATA/AUDIO/SFX6/SFX_120.VAG | 960 |
| DATA/AUDIO/SFX6/SFX_121.VAG | 6.176 |
| DATA/AUDIO/SFX6/SFX_122.VAG | 4.928 |
| DATA/AUDIO/SFX6/SFX_123.VAG | 4.736 |
| DATA/AUDIO/SFX6/SFX_124.VAG | 12.032 |
| DATA/AUDIO/SFX6/SFX_125.VAG | 9.536 |
| DATA/AUDIO/SFX6/SFX_126.VAG | 12.656 |
| DATA/AUDIO/SFX6/SFX_127.VAG | 8.512 |
| DATA/AUDIO/SFX6/SFX_128.VAG | 5.712 |
| DATA/AUDIO/SFX6/SFX_129.VAG | 12.496 |
| DATA/AUDIO/SFX6/SFX_130.VAG | 2.608 |
| DATA/AUDIO/SFX6/SFX_131.VAG | 5.248 |
| DATA/AUDIO/SFX6/SFX_132.VAG | 400 |
| DATA/AUDIO/SFX6/SFX_133.VAG | 2.800 |
| DATA/AUDIO/SFX6/SFX_134.VAG | 960 |
| DATA/AUDIO/SFX6/SFX_135.VAG | 960 |
| DATA/AUDIO/SFX6/SFX_136.VAG | 960 |
| DATA/AUDIO/SFX6/SFX_137.VAG | 960 |
| DATA/AUDIO/SFX6/SFX_138.VAG | 960 |
| DATA/AUDIO/SFX6/SFX_139.VAG | 960 |
| DATA/AUDIO/SFX7/SFX_140.VAG | 6.320 |
| DATA/AUDIO/SFX7/SFX_141.VAG | 2.560 |
| DATA/AUDIO/SFX7/SFX_142.VAG | 29.280 |
| DATA/AUDIO/SFX7/SFX_143.VAG | 9.104 |
| DATA/AUDIO/SFX7/SFX_144.VAG | 5.504 |
| DATA/AUDIO/SFX7/SFX_145.VAG | 12.016 |
| DATA/AUDIO/SFX7/SFX_146.VAG | 4.544 |
| DATA/AUDIO/SFX7/SFX_147.VAG | 1.888 |
| DATA/AUDIO/SFX7/SFX_148.VAG | 5.152 |
| DATA/AUDIO/SFX7/SFX_149.VAG | 960 |
| DATA/AUDIO/SFX7/SFX_150.VAG | 960 |
| DATA/AUDIO/SFX7/SFX_151.VAG | 960 |
| DATA/AUDIO/SFX7/SFX_152.VAG | 11.344 |
| DATA/AUDIO/SFX7/SFX_153.VAG | 12.608 |
| DATA/AUDIO/SFX7/SFX_154.VAG | 82.800 |
| DATA/AUDIO/SFX7/SFX_155.VAG | 7.184 |
| DATA/AUDIO/SFX7/SFX_156.VAG | 7.600 |
| DATA/AUDIO/SFX7/SFX_157.VAG | 11.232 |
| DATA/AUDIO/SFX7/SFX_158.VAG | 5.088 |
| DATA/AUDIO/SFX7/SFX_159.VAG | 5.408 |
| DATA/AUDIO/SFX7/SFX_160.VAG | 960 |
| DATA/AUDIO/SFX8/SFX_160.VAG | 960 |
| DATA/AUDIO/SFX8/SFX_161.VAG | 960 |
| DATA/AUDIO/SFX8/SFX_162.VAG | 5.120 |
| DATA/AUDIO/SFX8/SFX_163.VAG | 2.512 |
| DATA/AUDIO/SFX8/SFX_164.VAG | 18.544 |
| DATA/AUDIO/SFX8/SFX_165.VAG | 2.976 |
| DATA/AUDIO/SFX8/SFX_166.VAG | 2.496 |
| DATA/AUDIO/SFX8/SFX_167.VAG | 3.408 |
| DATA/AUDIO/SFX8/SFX_168.VAG | 2.128 |
| DATA/AUDIO/SFX8/SFX_169.VAG | 6.848 |
| DATA/AUDIO/SFX8/SFX_170.VAG | 3.360 |
| DATA/AUDIO/SFX8/SFX_171.VAG | 1.152 |
| DATA/AUDIO/SFX8/SFX_172.VAG | 960 |
| DATA/AUDIO/SFX8/SFX_173.VAG | 3.392 |
| DATA/AUDIO/SFX8/SFX_174.VAG | 1.360 |
| DATA/AUDIO/SFX8/SFX_175.VAG | 960 |
| DATA/AUDIO/SFX8/SFX_176.VAG | 960 |
| DATA/AUDIO/SFX8/SFX_177.VAG | 11.584 |
| DATA/AUDIO/SFX8/SFX_178.VAG | 1.376 |
| DATA/AUDIO/SFX8/SFX_179.VAG | 8.912 |
| DATA/AUDIO/SFX8/SFX_180.VAG | 1.712 |
| DATA/AUDIO/SFX8/SFX_181.VAG | 2.592 |
| DATA/AUDIO/SFX9/SFX_182.VAG | 33.088 |
| DATA/AUDIO/SFX9/SFX_183.VAG | 960 |
| DATA/AUDIO/SFX9/SFX_184.VAG | 960 |
| DATA/AUDIO/SFX9/SFX_185.VAG | 12.880 |
| DATA/AUDIO/SFX9/SFX_186.VAG | 5.552 |
| DATA/AUDIO/SFX9/SFX_187.VAG | 4.688 |
| DATA/AUDIO/SFX9/SFX_188.VAG | 1.104 |
| DATA/AUDIO/SFX9/SFX_189.VAG | 1.008 |
| DATA/AUDIO/SFX9/SFX_190.VAG | 13.424 |
| DATA/AUDIO/SFX9/SFX_191.VAG | 19.056 |
| DATA/AUDIO/SFX9/SFX_192.VAG | 5.552 |
| DATA/AUDIO/SFX9/SFX_193.VAG | 704 |
| DATA/AUDIO/SFX9/SFX_194.VAG | 2.112 |
| DATA/AUDIO/SFX9/SFX_195.VAG | 12.800 |
| DATA/AUDIO/SFX9/SFX_196.VAG | 22.960 |
| DATA/AUDIO/SFX9/SFX_197.VAG | 3.056 |
| DATA/AUDIO/SFX9/SFX_198.VAG | 2.976 |
| DATA/AUDIO/SFX9/SFX_199.VAG | 1.600 |
| DATA/AUDIO/SFX9/SFX_200.VAG | 1.536 |
| DATA/AUDIO/SFX9/SFX_201.VAG | 16.640 |
| DATA/AUDIO/SFX9/SFX_202.VAG | 1.568 |
| DATA/AUDIO/SFX9/SFX_203.VAG | 2.304 |
| DATA/AUDIO/SFX9/SFX_204.VAG | 7.808 |
| DATA/AUDIO/SPEECH/FRENCH.BIN | 5.066.752 |
| DATA/AUDIO/SPEECH/GERMAN.BIN | 5.232.640 |
| DATA/AUDIO/SPEECH/ITALIAN.BIN | 4.564.992 |
| DATA/AUDIO/SPEECH/SPANISH.BIN | 4.458.496 |
| DATA/AUDIO/SPEECH/SPEECH.BIN | 31.205.376 |
| DATA/BASEMENT.PAK | 27.107.632 |
| DATA/CD.PNG | 7.427 |
| DATA/DEN.PAK | 22.837.832 |
| DATA/FIRST.PAK | 34.389.600 |
| DATA/FMV/DUTCH.PSS | 59.883.524 |
| DATA/FMV/HIP.PSS | 4.882.436 |
| DATA/FMV/INTRO.PSS | 140.034.052 |
| DATA/FMV/KISS.PSS | 4.210.692 |
| DATA/FMV/LOSE.PSS | 10.829.828 |
| DATA/FMV/WON.PSS | 27.279.364 |
| DATA/FRONTEND.PAK | 6.280.936 |
| DATA/FRONTEND/COPY.ICO | 56.312 |
| DATA/FRONTEND/DEL.ICO | 42.272 |
| DATA/FRONTEND/VIEW.ICO | 54.440 |
| DATA/GAMES.PAK | 24.568.928 |
| DATA/GARAGE.PAK | 22.684.472 |
| DATA/GARDEN.PAK | 36.848.880 |
| DATA/GROUND.PAK | 31.493.152 |
| DATA/JIGSAW.PAK | 2.565.448 |
| DATA/LOAD.PAK | 126.704 |
| DATA/PRE_MESH.PAK | 1.043.696 |
| DATA/STARTUP.PAK | 1.913.344 |
| DATA/VIDGAME.PAK | 5.895.392 |
| DATA/WSLOAD.PNG | 119.111 |
| IOP/CDVDSTM.IRX | 34.705 |
| IOP/IOPRP280.IMG | 269.889 |
| IOP/LIBSD.IRX | 28.605 |
| IOP/MCMAN.IRX | 95.909 |
| IOP/MCSERV.IRX | 7.417 |
| IOP/PADMAN.IRX | 43.813 |
| IOP/RTFSSIOP.IRX | 26.048 |
| IOP/SDRDRV.IRX | 9.161 |
| IOP/SIO2MAN.IRX | 6.641 |
| IOP/STREAM.IRX | 190.496 |
| SLES_528.43 | 3.226.712 |
| SYSTEM.CNF | 56 |

**266 Dateien, 558.467.278 Byte**
