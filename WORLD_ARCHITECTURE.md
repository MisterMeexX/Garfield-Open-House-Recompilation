# Welt-Architektur: Koordinaten, Räume, Türen

Grundlage: die mit `tools/unpack_pak.py` entpackten Archive, im Detail `ground` und `first`, das Portalnetz
über alle Level. Aussagen über das Laufzeitverhalten sind als *Deutung* markiert, alles andere ist aus den
Dateien gemessen. Das Programm der Disc wurde erst später und nur für einzelne Fragen disassembliert
(`tools/disasm.py`, Abschnitt 4.16).

## 1. Kurzfassung

- **Alle Level liegen in einem gemeinsamen Weltkoordinatensystem.** Kein Raum beginnt lokal bei (0,0,0).
  Y zeigt nach oben.
- **Räume sind keine eigenen Einheiten.** Pro Stockwerk gibt es eine RenderWare-Welt (BSP) und ein
  Kollisionsmesh. Die Aufteilung in Räume existiert nur in den Ordnern der Assets und `.ape`-Dateien.
- **Objekt-Meshes sind lokal** und werden über `POS`/`ROT` aus den `.ape`-Dateien platziert.
- **Stockwerkswechsel sind Level-Ladevorgänge** über paarweise `AI_PORTAL`-Objekte.

## 2. Koordinaten-Quellen eines Raums

| Quelle | Koordinaten | Raumbezug | Bei Raum-Transformation |
|---|---|---|---|
| `world.rws` / `ffworld.rws` | Welt | **keiner**, räumliche BSP-Sektoren | Vertices, Normalen, Sektor-Boxen, BSP-Trennebenen, Kollisionsbaum |
| `cmesh.bin` / `ffcmesh.bin` | Welt | keiner | Vertices, Normalen, Dreiecks-Boxen |
| `camclis.bin` / `ffcam.bin` (Kamera-Mesh) | Welt | keiner | wie oben |
| `.ape` `POS` / `ROT` | Welt | Ordner | transformieren |
| `.ape` `SMOKE` (`AI_FURNACEDOOR`, Keller) | Welt, **nicht unter `POS`** | Ordner | transformieren |
| `.ape` Richtungen und Ausdehnungen | relativ | Ordner | bei Rotation anpassen |
| Objekt-`.rws` (Möbel, Türen, Sammelobjekte) | **lokal** | über `MESH`, siehe 2.3 | keine, folgt der Platzierung |
| Odies Startplatz (odieStart im Level-Katalog, aus dem ELF) | Level | Level | Level::odieStart() führt ihn durch den Root-Transform; Test in odie_test.cpp |
| Drehpunkt und Achse der Dekoration (world::findDecor) | Welt (aus POS/ROT der Instanz) | Instanz | transformieren; Test in decor_test.cpp |
| Konstanten im ELF | unbekannt | unbekannt | **nicht geprüft** |

Relative Werte in `.ape`: `SIZE`, `AXIS`, `DIST`, `SLIDE`, `VEL`, `RADIUS`, `RAD`, `WEBLEN`, `EMIT_SIZE`,
`PARAMS`.

### 2.1 RenderWare-Welt (`.rws`)

Aufbau: `0x24` TOC, `0x23` Textur-Dictionary, `0x0B` World. Die Welt ist **nicht** PS2-nativ vorkompiliert
(Format `0x4001007D`), Vertices liegen als Floats vor und sind direkt lesbar.

| | `ground` | `first` |
|---|---|---|
| Vertices / Dreiecke | 19.775 / 12.482 | 16.698 / 10.936 |
| Atomic-Sektoren / Plane-Sektoren | 32 / 31 | 15 / 14 |
| Sektoren mit Collision-Plugin (`0x11D`) | 17 | 14 |
| Bounding-Box X | -27.169 … 8.569 | -41.292 … 23.299 |
| Bounding-Box Y | -6.486 … 5.138 | -14.332 … 29.139 |
| Bounding-Box Z | -15.009 … 14.612 | -27.175 … 28.762 |

Die Welt-Boxen sind viel größer als das Haus, weil auch Außenkulisse enthalten ist. Texturnamen tragen keine
Raumkürzel, eine Raumzuordnung lässt sich daraus nicht ableiten. Trigger oder User-Data-Chunks kommen in den
beiden Welten nicht vor.

Plane-Sektor (innerer BSP-Knoten), gefolgt vom linken und rechten Kind:

```
u32 axis (0 = X, 4 = Y, 8 = Z), f32 split, u32 leftIsAtomic, u32 rightIsAtomic,
f32 leftValue, f32 rightValue                                                              (24 Byte)
```

Links liegt alles mit Koordinate `<= leftValue`, rechts alles `>= rightValue`; die Bereiche dürfen sich
überlappen. In allen 8 Level-Welten geprüft.

Atomic-Sektor (der Welt-Header nennt seine Box als Max, Min, der Sektor dagegen als Min, Max):

```
u32 matListBase, u32 numTriangles, u32 numVertices, f32 boxMin[3], f32 boxMax[3], u32, u32   (44 Byte)
f32 position[numVertices][3]
u32 normal[numVertices]        (gepackt)
u32 prelight[numVertices]
f32 uv[numVertices][2]
u16 triangle[numTriangles][4]  = material, v0, v1, v2
```

### 2.2 Mesh-Format `.bin` (Kollision und Kamera)

Gilt für **alle 16** `.bin`-Dateien in allen Archiven (Dateigröße passt exakt):

```
u32 numVertices
u32 numTriangles
f32 vertex[numVertices][3]
struct Triangle {              // 52 Byte
    u16 index[3];              // 0-basiert
    u16 id;                    // fortlaufend ab 1
    u32 attribute;             // z. B. 0, 2, 3, 8, 10, 11 (vermutlich Oberflächentyp)
    f32 normal[3];             // nicht normiert
    f32 center[3];             // Mitte der Dreiecks-AABB
    f32 halfExtent[3];         // halbe Ausdehnung der AABB
    u32 flags;                 // 0..7, Bedeutung offen
};
```

`center`/`halfExtent` stimmen in `ground` und `first` bei allen Dreiecken, die Normale ist bis auf einzelne
Ausnahmen parallel zum Kreuzprodukt. Bei Rotationen um andere Winkel als Vielfache von 90° müssen die Boxen
neu berechnet werden.

Dass `cmesh` die Kollision ist, folgt aus Name und Inhalt (*Deutung*). Ob das Spiel zusätzlich den
Kollisionsbaum der BSP nutzt, ist offen.

Das Kameramesh (`cmesh` der Kamera) ist kein Wandersatz für die Verfolgerkamera: Als zusätzliche Sperre hätte
es bei einem Rasterlauf über alle Level in etwa zwei Dritteln der Blickrichtungen die Kamera verkürzt, ohne dass
dort eine Wand im Weg lag. Es wird deshalb nur gezeichnet (Betrachter), nicht zur Kamerasteuerung benutzt.

### 2.3 Objektmodelle (`.rws`, Clump)

Umgesetzt in `formats::parseRwClumps`, `world::resolveModels` und `world::Level`.

**Aufbau:** `0x10` Clump mit Frame-Liste, Geometrie-Liste und Atomics. Die Geometrien sind nicht PS2-nativ.
Ein Dreieck steht als `v1, v0, material, v2` in der Datei.

**Platzierung:** Der **Wurzel-Frame zählt nicht**. Er enthält die Platzierung aus dem 3D-Programm: eine Kippung
um 90° und bei manchen Modellen genau die Weltposition aus der `.ape`-Datei. Würde man ihn anwenden, lägen die
Modelle flach und teils doppelt verschoben. Es gilt: Frames unterhalb der Wurzel, dann `ROT`, dann `POS`, dann
der Root-Transform des Levels.

**Zuordnung:**

| Objekt | Modell |
|---|---|
| mit `MESH` | Ordner der `.ape`-Datei, dann Elternordner, dann `ai2/`, `ai/`; eine Endung `.rws` ist optional |
| `COLLECTABLE` | `NAME` → `MESH` aus `STARTUP.PAK/collect.txt`, dann Suche wie oben |
| `AI_JIGSAWPIECE`, `AI_KEY`, `AI_BALL` | `collect/jigsaw.rws`, `collect/jskey01.rws`, `ai/bball.rws` |
| `AI_PERCOLATOR` | `ai/perc.rws` und `ai/perc_jar.rws` |
| `AI_CHEST` | `chest/chbase.rws` und `chest/chlid.rws` |
| `AI_ARLENEFLOWER` | `TYPE` 0/1/2 → `garden/fgdaff01`, `fgrose01`, `fgorch01` |

Die festen Pfade stehen als Strings im ELF. Welcher Typ welchen benutzt, ist *Deutung* nach den Namen.
Spinnen, Partikel und Generatoren bekommen kein Modell. Über alle 8 Level werden 882 Modelle platziert; drei
Verweise haben keine Datei im Archiv (`Kitchen2/door`, `LOVASE02`, `AI3/GRNdoor`).

**Durchscheinendes:** Die Deckkraft steht in der Materialfarbe (Lichtstrahlen 10–30 %, Glas, Wasser, Schmutz,
Umrisse der `AI_RETURN`-Ziele).

**Beleuchtung:** Geometrien mit dem Flag `0x20` und durchgehend schwarzen Vertexfarben beleuchtet das Spiel erst
zur Laufzeit. Sie werden voll hell dargestellt (Näherung).

**Annahmen, die nicht gesichert sind:**

- Reihenfolge der `ROT`-Achsen (X, Y, Z). Betrifft nur Objekte, die um mehr als eine Achse gedreht sind.
- Truhendeckel an der hinteren Oberkante des Unterteils (aus den Maßen beider Modelle abgeleitet).
- Perkolator und Kanne beide an `POS`.
- Die Schieflage von `AI_PICTURE` wird nicht angewendet.

### 2.4 Texturen

Umgesetzt in `formats::parseRwTextures`. Jede `.rws`-Datei bringt ihre Texturen selbst mit, in einem
plattformunabhängigen Wörterbuch (`0x23`), also **nicht** PS2-verwürfelt:

```
u16 numTextures, u16 (immer 1)
je Textur:  u32 numLevels, numLevels x Image (0x18), Texture (0x06: Filter/Adressierung, Name, Maske)
Image:      Struct (width, height, depth 8|32, stride), Pixel (stride x height), bei 8 Bit 256 x RGBA
```

Alpha reicht von 0 bis 255. Farbe auf dem Schirm = Textur x Vertexfarbe x Materialfarbe. Texturen mit mehr als
15 % Zwischenwerten im Alpha werden durchscheinend gezeichnet, die übrigen mit hartem Ausschnitt (Schwellwert
des Betrachters, nicht aus dem Spiel).

Über alle 8 Level findet jedes Material seine Textur. Die `.png`-Dateien der Archive (Effekte, Vorhänge,
Fernsehbilder) werden noch nicht verwendet.

## 3. Weltkoordinaten-Check

### 3.1 Belege für ein gemeinsames System

1. **Mesh zu Welt:** 1.255 von 2.213 `ground`-Kollisionsvertices und 1.834 von 3.027 `first`-Vertices fallen
   auf Weltvertices (Toleranz wenige Einheiten). Um 100 Einheiten verschoben sind es nur 0 bzw. 9.
2. **Räume verteilen sich über einen Grundriss:** Die `.ape`-Positionen der Räume liegen überwiegend
   nebeneinander. Ausnahme: `kitchen.ape` reicht auch in den Bereich des Flurs.
3. **Türen passen levelübergreifend:** Dieselbe Tür ist in beiden angrenzenden Leveln definiert, mit dem
   Drehpunkt auf der jeweils anderen Seite. Rechnet man die Mitte des Türblatts aus (`door.rws` + `POS` +
   `ROT`), liegen beide Definitionen bei 6 von 7 Türen nur 113–378 Einheiten auseinander (Türbreite ≈ 1.860).
   Ausnahme ist `HA_FGdoor` (1.883, Ursache offen).
4. **Stockwerke stapeln sich:** gleicher Grundriss in X/Z, versetzte Höhe.
5. **Sichtprüfung:** Im Betrachter (`apps/viewer`) fügen sich alle Innenlevel ohne Verschiebung zu einem
   Haus vom Keller bis zum Dach zusammen.

### 3.2 Räume nach `.ape`-Objektpositionen

Das sind die Hüllen der **Objektpositionen**, nicht die Wandgrenzen.

| Level | Raum | X | Z |
|---|---|---|---|
| ground | Wohnzimmer (`lounge`) | -22.986 … -12.935 | -9.713 … -14 |
| ground | Den (`den`, Objekte) | -22.809 … -12.937 | 413 … 10.295 |
| ground | Flur (`hallway`) | -8.305 … -4.750 | 918 … 9.938 |
| ground | Küche (`kitchen`) | -12.574 … -692 | -9.748 … 10.213 |
| ground | Hauswirtschaftsraum (`utility`) | 0 … 5.660 | -9.740 … -167 |
| first | Bad (`bathroom`) | -22.983 … -13.140 | 2.838 … 9.815 |
| first | Flur oben (`landing`) | -12.582 … -4.757 | -8.898 … 10.204 |
| first | Elternschlafzimmer (`master`) | -4.350 … 5.917 | -9.761 … 282 |
| first | Kleines Schlafzimmer (`smallbed`) | -4.171 … 5.906 | 2.537 … 10.253 |

`ground/den/den.ape` ist bytegleich mit der `den.ape` in `den.pak`. Die Ladeliste im ELF nennt sie für
`ground` nicht, sie ist also vermutlich ein ungenutzter Rest. Das Den ist ein eigenes Level (14).

### 3.3 Höhen

| Level | LEVEL-ID | Kollisionsmesh Y | Anmerkung |
|---|---:|---|---|
| `basement` | 2 | -8.891 … -73 | |
| `ground` | 3 | -4.164 … 4.723 | Hauptboden Y = **-4.093** |
| `first` | 4 | -3.878 … 5.186 | Hauptboden Y = **331** (Abstand 4.424) |
| `attic` | 5 | 1.394 … 12.566 | |
| `garden` | 11 | -5.746 … 17.890 | umschließt das Haus (X/Z ca. ±30.000) |
| `garage` | 12 | -4.872 … 994 | östlich anschließend (X bis 12.659) |
| `games` | 13 | 312 … 4.368 | Obergeschoss |
| `den` | 14 | -4.104 … -286 | Erdgeschoss |

Die Y-Bereiche benachbarter Stockwerke überlappen (Treppenhaus). `ground` und `first` teilen dabei fast keine
Vertices (2 im Kollisionsmesh): Gemeinsame Bereiche sind **doppelt und unterschiedlich modelliert**.

## 4. Türen und Portale

### 4.1 Format `.ape`

Klartext, Blöcke aus Typzeile, Schlüssel-Wert-Zeilen und `END`. `#` kommentiert aus. `CREATE_AI "Name"`
erzeugt das zuvor definierte Objekt. `CHECKPOINT` ist ein benannter Punkt ohne `CREATE_AI`.

```
AI_LOCKEDDOOR                       AI_PORTAL
    POS   x, y, z   (Drehpunkt)         POS    x, y, z
    ROT   x, y, z   (Grad)              ROT    x, y, z
    NAME  "D_HAdoor"                    NAME   "D_HAPortal"
    ID    0                             LEVEL  14              (Ziel-Level)
    DIR   1                             SIZE   0, 0, 0         (Trigger-Box)
    MAX   90        (Öffnungswinkel)    DELAY  0
    MESH  "door"                        PATH   ""              (-> CHECKPOINT)
    CAM   "D_HACam" (-> CHECKPOINT)     CAM    "D_HACam"       (-> CHECKPOINT)
    PORT  "D_HAPortal" (-> AI_PORTAL)   PLAY   "D_HAPortplay"  (-> CHECKPOINT)
END                                 END
```

Alle Verweise (`CAM`, `PLAY`, `PATH`, `PORT`) lösen sich innerhalb desselben Levels auf.

Sonderfälle: Bei `AI_PICTURE` ist `ROT` eine einzelne Zahl statt eines Vektors. Bei `AI_PARTICLE` hat `SIZE`
nur zwei Werte (Partikelgröße), die räumliche Ausdehnung steht in `EMIT_SIZE`.

### 4.2 Drei Arten von Übergängen

| Art | Erkennung | Beispiele |
|---|---|---|
| Innentür, kein Laden | `AI_LOCKEDDOOR` mit `PORT ""` | `BAdoor`, `MBdoor`, `SBdoor`, `GRNdoor` |
| Leveltür | `PORT` zeigt auf Portal mit `SIZE 0,0,0` | `D_HAdoor`, `UT_GAdoor`, `LA_GRdoor` |
| Treppen-Trigger | Portal mit `SIZE` > 0, `DELAY 3`, `PATH` | Keller, Obergeschoss, Dachboden |

`AI_DOOR` kommt nur dreimal im Keller vor (Schränke, Gefrierschrank) und ist kein Raumübergang.
`ground` und `first` enthalten kein `AI_DOOR`. `ID` ist vermutlich die Schloss-Kennung (*Deutung*).

### 4.3 Portalnetz

Jeder Übergang besteht aus zwei gleichnamigen Portalen, eines pro Level (20 Portale = 10 Paare).

| Portalname | Verbindet |
|---|---|
| `GF_FFPort` (Treppe) | ground (3) ↔ first (4) |
| `GF_BPortal` (Treppe) | ground (3) ↔ basement (2) |
| `AT_FFPortal` (Treppe) | first (4) ↔ attic (5) |
| `HA_FGPortal` | ground (3) ↔ garden (11) |
| `UT_FGPortal` | ground (3) ↔ garden (11) |
| `UT_GAPortal` | ground (3) ↔ garage (12) |
| `D_HAPortal` | ground (3) ↔ den (14) |
| `D_LOPortal` | ground (3) ↔ den (14) |
| `LA_GRPortal` | first (4) ↔ games (13) |
| `FF_BLPortal` | first (4) ↔ garden (11) |

*Deutung* des Ablaufs: `LEVEL` lädt das Ziel, dort wird das gleichnamige Portal gesucht und die Figur an dessen
`PLAY`-Punkt gesetzt. Bei Treppen läuft sie vorher `DELAY` lang zum `PATH`-Punkt. Dazu passt, dass bei
`GF_FFPort` der `PATH` im Erdgeschoss nach oben und im Obergeschoss nach unten zeigt, während `PLAY` jeweils
auf der eigenen Etage liegt.

### 4.4 Begehen: Befunde und eigene Regeln

Befunde an den Kollisionsmeshes:

- Öffnungen der Innentüren sind frei; die Tür ist nur das Objekt `AI_LOCKEDDOOR`.
- Die Türen zum Garten (`HA_FGPortal`, `UT_FGPortal`, `FF_BLPortal`) sind im Mesh als Wand geschlossen.
- Treppen sind echte Stufen von 380 bis 395 Einheiten, am Garageneingang bis 457.
- `PLAY`-Punkte liegen auf der eigenen Seite und teils rund 1.000 Einheiten über dem Boden.

Der Nachbau (`world::CollisionWorld`, `moveWalker`, `Explorer`) hält jedes Dreieck für fest und wertet
`attribute` und `flags` nicht aus. **Maße und Übergangsregeln sind selbst gewählt, nicht aus dem Spiel
rekonstruiert:** Radius 250, Höhe 900, Augenhöhe 800, Stufe 480, Schwerkraft 9.000/s², Sprung 3.800/s.

| Übergang | Auslöser |
|---|---|
| Portal mit `SIZE` > 0 | Figur in der Box (`SIZE` als volle Ausdehnung) und in Richtung `PATH` unterwegs |
| Gegenstück zu einer Treppe | Linie am Portal, Richtung von `PLAY` zum Portal |
| Tür | Linie mittig zwischen beiden `PLAY`-Punkten, ausgerichtet nach `ROT` |
| verschlossene Wand | Dagegenlaufen bis 1.200 Einheiten vor der Linie |

Hat das Ziellevel an derselben Stelle Boden, geht es ohne Sprung weiter, sonst am `PLAY`-Punkt des
Gegenstücks. `garfield_inspect` läuft alle 20 Übergänge zur Probe ab und öffnet dabei die Türen.

### 4.5 Raumtüren

Befunde:

- Das Modell `door.rws` reicht vom Scharnier (`POS`) rund 1.800 Einheiten entlang der lokalen −X-Achse; `POS`
  liegt auf halber Türhöhe.
- `PLAY`- und `CAM`-Punkte liegen bei allen Türen auf der lokalen −Z-Seite. `DIR * MAX` Grad um die Hochachse
  schwingt die Tür also von dort weg. *Deutung*, aber ohne Ausnahme.
- Die Haustür (`HA_FGdoor`) ist doppelt breit. Jedes Level hat **einen** beweglichen Flügel, die andere Hälfte
  ist feste Weltgeometrie; Haus und Garten bewegen verschiedene Hälften.
- `GF_Bdoor` verlangt `Kitchen2/door`, das fehlt. Verwendet wird `ai2/door.rws` (*Annahme*).
- Für `GRNdoor` gibt es kein Modell; sie ist nicht nachgebaut.

Eigene Regeln (`world::DoorSet`), nicht aus dem Spiel rekonstruiert:

- Gleichnamige Türen haben einen Zustand. Beim Öffnen bewegt sich, was von der Figur weg schwingt, sonst
  schwingt die Tür auf sie zu und wartet, solange sie im Weg steht.
- Türblatt als senkrechte Fläche mit 120 Einheiten Dicke; Öffnen dauert 0,6 s.
- Übergänge hinter einer geschlossenen Tür lösen nicht aus.
- Schlösser siehe 4.7.
- **Schranktüren** (`AI_DOOR` mit `FREE TRUE` und `AXIS 2`, also senkrechter Achse): `CupDoor01` und `CupDoor02`
  im Keller verhalten sich wie Raumtüren. Mit `DIR` schwingen beide in den Raum; `MAX` fehlt, 90° sind angenommen.
  Wer im Schwenkbereich steht, muss zurücktreten. Der Deckel `FreezerDoor` (`AXIS 3`, `FREE FALSE`, löst einen
  Gegenstand aus) bleibt unbeweglich.

### 4.6 Stellvertreter in der Weltgeometrie

Jedes Level bildet nach, was außerhalb liegt. Zusammen gezeichnet, verdeckt das die echten Level.
`world::findStandIns` markiert solche Dreiecke; sie entfallen nur, solange ihr Ersatz sichtbar ist. Die
Merkmale sind an den Daten abgelesen, die Schwellwerte selbst gewählt.

| Stellvertreter | Erkennung | entfällt neben |
|---|---|---|
| Sichtblende statt Außenwelt | ohne Textur oder `JSblank` **und** kein eigener Boden darunter | Garten (11) |
| feste Türhälfte (Haustür, Kellertür) | ebene Fläche in Türgröße bei der Tür eines anderen Levels, samt Knauf | diesem Level |
| Kopie des anderen Geschosses | Erdgeschoss: ganz über Y = 100; 1. Stock: ganz unter Y = 251 | dem anderen Geschoss |

Untexturierte Flächen *mit* Boden darunter sind echte Details (Keller, Dachboden) und bleiben. Geprüft wurde
per Bildschirmfoto an allen Raumtüren und im Treppenhaus zwischen Erdgeschoss und 1. Stock, nicht an jeder
Stelle der Level. Ob die anderen Treppen solche Kopien enthalten, ist offen. Betroffen ist nur die Darstellung;
Kollision und Objektmodelle bleiben unverändert.

### 4.7 Schlüssel und Schlösser

`AI_KEY` hat `NAME`, `COL`, `CAM`, `PLAY`, aber keinen Verweis auf eine Tür; die Namen kommen auch im ELF nicht
vor. Die Zuordnung in `world::locks()` ist deshalb **erschlossen, nicht aus dem Spiel gelesen**:

| Tür-`ID` | Tür | Schlüssel | liegt in Level |
|---:|---|---|---|
| 0 | `D_HAdoor`, `D_LOdoor` | — | |
| 1 | `SBdoor` | `SBkey` | 3 `ground` |
| 2 | `GF_Bdoor` | `Bkey` | 3 `ground` |
| 3 | `MBdoor` | `MBkey` | 14 `den` |
| 4 | `LA_GRdoor` | `GRkey` | 4 `first` |
| 5 | `UT_FGdoor` | `BGkey` | 4 `first` |
| 6 | `BAdoor` | `BaseKey` | 2 `basement` |
| 7 | `UT_GAdoor` | `GAkey` | 4 `first` |
| 8 | `FF_ATdoor` | `ATkey` | 13 `games` |
| 9 | `HA_FGdoor` | — | |
| 10 | `GRNdoor` | `GHkey` | 12 `garage` |
| 11 | `FF_BLdoor` | `BLkey` | 5 `attic` |

Sichere Anhaltspunkte sind die Namen (`SB`, `MB`, `AT`, `BL`, `GA`). Schwächer belegt sind `BaseKey` → Bad
(übrig gebliebene Nummer), `BGkey` → Hintergarten und `GRkey` → Spielzimmer statt Gewächshaus. Jeder Schlüssel
liegt hinter Türen mit kleinerer `ID`. Ob die Haustür im Spiel verschlossen ist, ist offen; hier ist sie offen.

`garfield_inspect` spielt das durch: Von der Diele aus sind mit verschlossenen Türen alle 10 Schlüssel
erreichbar. Das belegt, dass die Zuordnung spielbar ist, nicht dass sie dem Original entspricht. Aufgehoben
wird im Vorbeigehen (selbst gewählt); `CAM` und `PLAY` des Spiels werden nicht nachgestellt. `GHkey` bewirkt
nichts, weil `GRNdoor` kein Modell hat.

### 4.8 Puzzleteile

60 `AI_JIGSAWPIECE` (`jig01`–`jig60`) mit `POS`, `NAME` und `REWARD`, alle per `CREATE_AI` angelegt. Sie werden
nach derselben Regel aufgehoben wie die Schlüssel (`world::findPickups`): höchstens 500 Einheiten seitlich,
200 unter den Füßen, 300 über dem Kopf. Bis 700 seitlich greift die Figur, wenn zwischen ihrer Brust und dem
Gegenstand weder Kollisionsfläche noch Türblatt liegt. Das braucht es für `jig47`: Das Fach hinter `CupDoor02`
ist 537 Einheiten hoch, die Figur 900. Alle Werte sind selbst gewählt.

Offen ist:

- **`REWARD`** hat die Werte 0, 1, 2 (36, 15, 9 Teile). Das Programm kennt drei Puzzles (`Jig0Complete` bis
  `Jig2Complete`), deren Bretter in `JIGSAW.PAK` aber 48, 30 und 20 Felder haben. Der Wert wird deshalb nicht
  ausgewertet.
- **Erscheinen im Spiel:** Das Programm nennt `jig01`–`jig07` beim Namen. Vermutlich tauchen sie erst nach
  einer Aufgabe auf; hier liegen alle von Anfang an da.

`garfield_inspect` erreicht mit Laufen, Springen und Klettern alle 60. Sprunghöhe und Laufwerte sind selbst
gewählt, das sagt also nichts über das Original.

### 4.9 Kletterstangen

Drei `AI_CLIMBPOST` mit nur `POS` und `MESH`; Fuß, Spitze und Achse kommen aus der Hülle des Modells. Selbst
gewählt: Greifen bis 600 Einheiten, 330 Abstand zur Achse, 1500 Einheiten pro Sekunde, Drehen um die Stange,
Absprung mit der normalen Sprungkraft. Zu `jig01`, `jig59` und `jig60` führt `FGpole02`.

### 4.10 Die Figur

`garfield/*.rws` enthält je Datei Texturen, ein geskinntes Modell (53 Knochen, ein Gewicht je Vertex) und eine
Animation. Gelesen werden RpHAnim-Skelett, Skin-Plugin und das Standard-Keyframe-Schema. Geprüft: Die
Drehungen des ersten Bildes von `idle1` stimmen mit den Frames der Bindepose überein; die Figur ist rund 790
Einheiten hoch, Blick nach +Z. Genutzt werden Idle, Walk, Run, Jump, Klettern und Tür (`character.cpp`);
Kick, Schieben, Staubsauger und weitere liegen ungenutzt da. Wann welche Bewegung läuft, die Verfolgerkamera
und das Licht auf der Figur sind selbst gewählt.

### 4.11 Ton

`.vag` (mono, Musik 22050 Hz, Geräusche 11025 Hz). Die Musik ist nach Dateinamen den Leveln zugeordnet
(`musicOf`); für Garage und Den gibt es keine eigene, dort läuft die Hauptmusik `GF.VAG`. Welche Jingles zu
welchem Ereignis gehören, ist unbekannt und selbst gewählt.

Die Tonliste des Programms liegt bei `0x467B90` (216 Einträge zu 16 Byte: Zeiger auf den Namen, Rate, Art,
Kennung). Die Nummern 0 bis 9 sind Musikdateien (`music\video.vag` = 7, `menu.vag` = 8), von 10 an folgen die
Effekte: Eintrag n ist `SFX_<n - 10>.VAG` (die Einträge 10 und 11 teilen sich `SFX_1`). Aufgerufen wird mit
`0x357880` (Nummer, Lautstärke) oder `0x357A20` (feste Lautstärke), `a1` ist die Listennummer. Zugeordnet sind unter
anderem Tür (39), Schranktür zufallend (12), Schublade auf/zu (13/28), Schieben (143), Rennen (131) und die
Minispiel-Töne (178, 163, 169); der Rest steht in [ROADMAP.md](ROADMAP.md). Kein Aufruf gehört zu Schritten.
Das Zufallen (`DoorSet::takeLatches`) gilt nur für `AI_DOOR`; Raumtüren und Öffner bleiben still. Die
Klasse eines Aufrufs lässt sich über die Namenstabelle bei `0x474560` (je Klasse zwei Funktionszeiger) und deren
Vtables (`0x50B810`, `0x50D050` und weitere) bestimmen.

### 4.12 Aufräum-Aufgaben

Belegt durch die Daten: `COLLECTABLE` (Name wie in `collect.txt`, `POS`, `ROT`) ist ein herumliegender
Gegenstand, `AI_RETURN` (`COLLECT`, `MESH`, `POS`, `ROT`, selten `RADIUS`) sein Platz. Das Modell unter
`MESH` zeigt den zurückgestellten Gegenstand und erscheint erst dann. `AI_COLLECTGEN` gibt auf Auslösen
einen Gegenstand aus (Gefrierfach im Keller: Hackfleisch).

- Es gibt 100 Plätze für 94 Gegenstände; die sechs Plätze des Den liegen auch im Erdgeschoss-Archiv.
- `KIpasta` und `KIsauce` liegen nirgends aus; das Programm vergibt sie als Belohnung (siehe 4.16).
- `FGnermal` hat keinen Platz (Wettrennen mit Nermal) und bleibt liegen.

Selbst festgelegt: Aufgehoben und abgelegt wird im Vorbeigehen, ohne Begrenzung der Traglast.
Ohne `RADIUS` gilt 1000 waagerecht, in der Höhe 1000 unter bis 3200 über den Füßen. Der Spender wird mit
`E` ausgelöst, der Gegenstand erscheint an dessen `POS` (die Wurfbahn `VEL` ist nicht nachgebildet).

### 4.13 Bewegliches

`AI_PUSH` und `AI_CHAIR` (`AXIS`, `DIST`) werden geschoben, `AI_DRAWER` (`SLIDE`, `SPEED`) mit `E`
auf- und zugezogen. Kollidiert wird mit der Hülle des Modells.

`AXIS` ist **erschlossen**: 1 = +x, 2 = −x, 3 = +z. Mit dieser Zuordnung ist für alle acht geprüften
Objekte der Weg `DIST` im Kollisionsmesh frei (Strahl ab der Mitte). Schubladen kommen in ihrem eigenen
System nach +z heraus (beide stehen mit dem Rücken zur Wand). Selbst festgelegt: Schiebetempo 1200.

### 4.14 Statisten

Spinnen (`AI_WALKSPIDER`, `AI_DROPSPIDER`) und Arlene (`AI_GENERIC`, `CLASSNAME FGarlene`) stehen mit ihrer
Ruhebewegung am Platz; eine Fadenspinne `WEBLEN` unter ihrem Ankerpunkt. Wie sie sich bewegen und die Figur
verfolgen (`world/motion.h`), ist selbst gewählt, ebenso die Bewegung der Aufziehfiguren.

### 4.15 Odie, Nermal, Staubsauger, Timer

Aus dem Programm (`SLES_528.43`, Geschwindigkeiten in Einheiten je Millisekunde): Odies Zustände Ruhe, Gehen,
Rennen, Folgen, Drehen, Getreten (`AI_ODE`, 0x3983D0 ff.): in Ruhe 1 % je Bild zum Drehen; ab Abstand 150 und ohne
Abklingzeit würfelt er (rand % 1000: 0 oder 2 Rennen, 1 Gehen, sonst Folgen); Tempo 10, 4 und 2 (getreten, 30 Bilder,
danach 500 Bilder Pause); Gehen und Rennen enden unter Abstand 1500. Das Programm läuft mit 50 Bildern je Sekunde,
`world::updateOdie` rechnet in diesen Schritten. Odies Startplätze stehen je Level im Katalog. Nermal erscheint,
sobald das Paket (`FGnermal`) am Briefkasten aufgehoben ist. Der Staubsauger saugt mit einer Stärke, die mit 200 je
Sekunde bis ±100 steigt; Strahllänge 250 + 20·|Stärke| ab Düse − 250; nur das nächste Ziel; Spinnen ab Stärke 85.
Der Haus-Timer beginnt bei 30600 s; sind alle 15 Aufgaben erledigt, läuft `won.pss`, ist die Zeit um, `lose.pss`.
Selbst festgelegt: Abklingzeit nach Odies Aufprall (150 Bilder), Auslöser von Nermals Bemerkungen (Texte 607 bis 610),
Reichweite des Tritts.

### 4.16 Puzzle-Bretter und Dekoration

Die Maske `jigbit01..03` färbt jedes Teil einzeln; `game::cutPieces` füllt gleiche Farben zusammen (4er-Nachbarschaft)
und liefert 48, 30 und 20 Teile; die Teile kommen aus einem Fach (Tonlistennummern 122/135/142 beim Blättern,
Einrasten, Fertig). Der Tisch (`AI_JIGPUZZLE`) öffnet sich ab 50 gefundenen Teilen. Dekoration: Uhrzeiger und
`AI_rocker` drehen sich um die z-Achse ihres Modells durch den Ursprung der Instanz; Takt und Ausschlag sind selbst
gewählt.

### 4.16a Öffner, Truhen, Bälle

- `AI_OPENER` (`world/doors.cpp`) ist eine Tür mit Schwingwinkel ±SWING nach `DIR`.
- `AI_CHEST` (`world/decor.cpp`, `world/explorer.cpp`): Der Deckel (`chlid`) schwingt um die hintere Oberkante des
  Truhenmodells; Achse und Vorzeichen folgen der Drehung der Instanz. `garfield_inspect` prüft für jede Truhe,
  dass sich der Deckel nach oben hebt. `E` in `kChestReach` öffnet und schließt sie (Cue::Chest, Ton 39).
- `AI_BALL` (`world/balls.cpp`): Mittelpunkt und Radius aus den `Level`-Instanzen, also durch den Root-Transform
  geführt; Schwerkraft, Rollreibung und Rückprall sind selbst festgelegt. Der Ball prallt an der Kollision ab
  und wird von Garfield angestoßen.
- `garfield_inspect extracted\DATA --props` prüft die Welt-Bounding-Boxen aller 886 platzierten Modellinstanzen, den
  Bodenkontakt der Bodenmöbel (`AI_PUSH`, `AI_CHAIR`, `AI_CHEST`) sowie die Deckungsgleichheit der 10 beweglichen
  Kollisionsquader mit ihren Modell-AABBs (0 Fehler).
- Alle drei sind Koordinatenquellen und stehen mit Root-Transform in `tests/doors_test.cpp`,
  `tests/decor_test.cpp` und `tests/props_test.cpp`.

### 4.16b Minispiel

`VIDGAME.PAK` enthält Modelle (`block1..8` mit 50 Einheiten, `aster1/2`, `planet1..3`, `gasring`, `frame`,
`skydome`) und keine Regeln. Das Minispiel (`game/arcade.*` ohne Grafik, `apps/game/arcade_scene.*` für die Szene)
folgt den Regeln des Programms (0x37E4B0 bis 0x38A000, Beschreibung in `game/arcade.h`): ein Columns-Spiel mit
5 x 16 Zellen zu 50 Einheiten, Dreierstapeln aus `block1..8` und Kettenreaktionen. Die Szene (`frame` als Brunnen,
Würfel, Asteroiden, Planeten, `skydome`) hat eine feste Kamera; die farbige Kachel der Würfel (`TILESET`) liegt in
den Modellen hinten und wird deshalb um 180 Grad gedreht nach vorn gestellt. Die Szene geht über den Figurenkanal des Renderers (`setFigure`); ihre Texturen hängen hinter denen der Figuren
(`ArcadeScene::setTextureBase`). Menütexte 135 bis 156 und die Wertungen (149 bis 151) stammen aus den Spieltexten,
die Musik ist `VIDEO.VAG`. Die Töne (178, 163, 169) stammen aus den Aufrufen des Programms. Die Highscores
stehen in `garfield.arcade`, je Stufe fünf Einträge mit drei Buchstaben (selbst festgelegt; eine Belohnung für den
Highscore kennt das Programm nicht). Das Minispiel liegt außerhalb der Spielwelt und
hat keine Koordinaten, die durch einen Root-Transform müssten.

### 4.17 Anzeige und Spielstand

Unten links stehen die Inventarbilder (`INV_TEX`, PNG in `STARTUP.PAK`) der getragenen Gegenstände.
Der Spielstand `garfield.sav` ist ein eigenes Textformat (`world/save_state.h`), nicht das der PS2.
Türstellungen werden nicht gespeichert. Die Puzzle-Bretter speichern ihre eingesetzten Teile (`board <n> <Teile>`).

Open„Open Doors“

1. **Räume müssen nicht verschoben werden, um zusammenzupassen.** Die Positionen stimmen bereits. Die Arbeit
   liegt im gleichzeitigen Laden mehrerer Level.
2. **`RwFrame` allein bewegt die statische Welt nicht.** Eine `RpWorld` hängt an keinem Frame. Der eigene
   Weltleser (`formats::parseRwWorld`) umgeht das für **ganze Level**: `world::Level` führt Geometrie und
   BSP-Ebenen durch den Root-Transform. Für unabhängige **Räume** muss die Geometrie weiterhin je Raum
   aufgeteilt werden.
3. **Raumzuordnung muss erst erzeugt werden**, für Weltdreiecke und Kollisionsdreiecke (z. B. über von Hand
   definierte Raumvolumen).
4. **Doppelte Inhalte beim Zusammenführen:** Türen (zwei Definitionen je Öffnung), Treppenhausgeometrie,
   Außenkulisse jedes Levels, gemeinsam genutzte Objekte.
5. **Namensräume:** Objektnamen müssen über Level hinweg eindeutig gemacht werden (Portale und Türen heißen
   absichtlich gleich).

## 6. Offene Punkte

- Weitere fest im ELF codierte Positionen (Kamera, KI, Spezialfälle).
- Animations-`.rws` (`ANIM`): ob Keyframes absolute Positionen enthalten.
- Objektmodelle: die Annahmen aus 2.3; Skinning und Animationen (animierte Modelle stehen in Ruhehaltung).
- `SIZE` der Portale: volle oder halbe Ausdehnung.
- Bedeutung von `attribute` und `flags` im Mesh-Format.
- Aufbau des Kollisionsbaums (`0x11D`) und ob ihn das Spiel verwendet. Der Weltleser überspringt ihn.
- Separate Kulissen wie `main/skydome.rws` und die `.png`-Effekttexturen werden noch nicht gelesen.
- Laufzeitbeleuchtung (Lichter, Farben und Stärken) ist nicht rekonstruiert.
