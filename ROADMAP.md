# Fahrplan

Stand: spielbare PC-Fassung. Start über `Spielen.cmd`, Anleitung in [README.md](README.md) (englisch).

## Fertig

- Archive, Welt, Modelle, Texturen, Kollision, Betrachter
- Laufen, Springen, Levelwechsel, Raum- und Schranktüren
- Schlüssel und Schlösser, Puzzleteile (alle 60 erreichbar), Klettern an den Stangen
- Aufräum-Aufgaben einschließlich der Lasagne-Zutaten: Nudeln für das gewonnene Rennen gegen Nermal und Odie,
  Soße von Arlene für die Blumen
- Kisten und Stuhl zum Schieben, Schubladen, Staubsauger, Fernsehantenne, Aufziehfiguren, Spinnen
- Garfield, Nermal, Odie, Arlene und Spinnen animiert
- Titelbild, Pausen- und Optionsmenü, Aufgabenliste, Texte in der Schrift des Spiels
- Puzzle-Bretter aus den Masken der Disc (48, 30 und 20 Teile), Teile aus dem Fach auf das Brett setzen; der Tisch
  öffnet sich mit mindestens 50 gefundenen Teilen
- Sechs Sprachen, im Spiel umschaltbar; Sprachausgabe, soweit die Disc welche hat
- Filme (`FMV/*.pss`, MPEG-2) mit eigenem Decoder: Logo, Intro nach der Sprachwahl, Gewonnen, Zeit abgelaufen
- Odie (Zustände aus dem Programm, Treten, Aufprall) und Nermal (Paket am Briefkasten), Staubsauger mit Saugstärke
  und Reichweite aus dem Programm, Haus-Timer des Originals (30600 s)
- Speedrun-Modus mit Bestzeiten
- Minispiel „Videospiel“ (Titelmenü) mit den Regeln des Programms (0x37E4B0 bis 0x38A000): ein Spiel wie „Columns“ mit
  Brunnen aus 5 x 16 Zellen, Dreierstapeln aus verschiedenen Würfeln (`block1..8`, farbige Kachel nach vorn), Drehen,
  schneller Fall, drei oder mehr Gleiche in vier Richtungen, Nachrutschen mit Kettenreaktion, dreieckige Wertung
  mal (Stufe + 1), Lob ab 13 Punkten (GOOD JOB / OUTSTANDING / SUPERB), Spielende bei gesperrter Einwurfreihe,
  drei Stufen (5/6/8 Farben, 6/8/10 Einheiten je Bild), Töne 178, 163 und 169 aus den Aufrufen, Texte 135 bis 156,
  Musik `VIDEO.VAG`; Highscore-Liste mit Namenseingabe in `garfield.arcade`
- Objekte: Öffner (`AI_OPENER`) schwingen wie Türen, Truhendeckel (`AI_CHEST`) heben sich mit `E`, Bälle (`AI_BALL`)
  rollen, prallen ab und lassen sich anstoßen
- Puzzle-Zwischenstände (eingesetzte Teile je Brett) stehen im Spielstand
- Tastatur, Maus, XInput- und Windows-Joystick-Gamepads
- Grafik: Original, HD (MSAA, Schatten, Umgebungsverdeckung), Retro
- Launcher: fragt beim ersten Start nach dem Disc-Abbild und entpackt es
- Release-Paket: `tools\package.ps1` baut, testet und packt nach `dist\`, ohne Spieldateien

## Angenähert oder selbst festgelegt

- Sprung, Kamera und Kegel des Staubsaugers; Bewegung der Spinnen und Aufziehfiguren
- Standort von Nermal (aus der Umgebung erschlossen), Countdown des Rennens, Hürden ohne Kollision
- Odie: Abklingzeit nach dem Aufprall; Nermals Bemerkungen (Auslöser selbst gewählt)
- Puzzle: Schnittform aus den Masken, Einrastabstand, Handgeschwindigkeit
- Minispiel: Regeln, Wertung, Stufenwerte und Töne stammen aus dem Programm. Selbst festgelegt sind die Größe der
  Highscore-Liste (fünf Einträge), die Namenslänge (drei Buchstaben), die feste Kamera, die Bewegung von Asteroiden
  und Planeten im Hintergrund, die Drehung verschwindender Würfel und die Tastenbelegung. Eine Belohnung im
  Hauptspiel für den Highscore gibt es im Programm nicht: Außerhalb der Minispiel-Klassen liest nichts den Punktestand
- Öffner, Truhe, Bälle: Schwingwinkel, Öffnungsdauer, Reichweite und Ballphysik (Schwerkraft, Reibung, Rückprall)
  sind selbst festgelegt; die Positionen und Achsen stammen aus den Daten
- Timer-Stufen 60 und 120 Minuten sowie „aus“ (Original: 8,5 Stunden)
- Geräusche: Zuordnung aus den Aufrufen des Programms (Tonlistennummer minus 10). Das Programm spielt Töne an
  rund 150 Stellen über `0x357880` (Nummer, Lautstärke 16383) und an zehn über `0x357A20`; von den 204 Effekten der
  Disc ist damit nur ein kleiner Teil belegt. Schrittgeräusche gibt es nicht, weil kein Aufruf zu Gehen, Laufen oder
  Landen gehört (die Töne um 0x35BF00 gehören zu Partikeleffekten, 0x35EA00 bis 0x364180 zu Szenenobjekten).
  Zuletzt zugeordnet: das Zuschieben der Schublade (Tonliste 28, `0x396A98`) neben dem Aufziehen (13). Nicht
  übernommen, weil sich der Auslöser im Spiel nicht belegen lässt: das Einrasten einer Tür (12, `0x3AFA1C`), die
  Klassen `0x3B2150` und `0x3B2910` (7, 11, 14), die Töne 22 und 44 (`0x407740`, `0x3F4080`) und 188 bis 191
- Dekoration: Uhrzeiger laufen mit der Spielzeit, Pflanzen und Jalousien (`AI_rocker`) schwanken um zwei Grad
- Das Gewinn-Video läuft, sobald alle Aufgaben erledigt sind; danach geht das Spiel weiter

## Offen

- `AI_ANIM`: In keinem Level ist ein Animationsname gesetzt, es gibt nichts zu spielen
- Odies Zustände 3 bis 5 (Schnüffeln, Fußabdruck, Fressen): Sie brauchen Knochen (`AI_PROJECTILEBONE`) und
  Fußabdruck-Objekte (`foot%d`), die in keiner `.ape` der Disc vorkommen
- Minispiel: Hintergrundbewegung und Highscore-Belohnung (siehe oben)
- Controller wurden nicht mit echter Hardware erprobt
- Getestet ist nur die europäische Fassung
## Grenzen

Wo etwas selbst festgelegt wurde, steht das in [WORLD_ARCHITECTURE.md](WORLD_ARCHITECTURE.md).
Der Probelauf (`garfield_inspect`) beweist Erreichbarkeit mit den hiesigen Bewegungswerten, nicht dass sich
das Original genauso spielt.
