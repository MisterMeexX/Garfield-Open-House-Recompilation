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
- Minispiel „Videospiel“ (Titelmenü): Würfelmauer abräumen mit Modellen, Texten (135 bis 156) und Musik aus
  `VIDGAME.PAK` und `VIDEO.VAG`; drei Stufen, Leben, Wertung (GOOD JOB / OUTSTANDING / SUPERB), Highscore-Liste mit
  Namenseingabe in `garfield.arcade`; die Regeln sind ein Eigenbau (siehe unten)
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
- Minispiel: `VIDGAME.PAK` enthält nur Modelle (acht Würfel, zwei Asteroiden, drei Planeten, Rakete, Himmelskugel); die
  Spielregeln liegen im Programm in einem Objektsystem von rund zehn Klassen (0x37E4B0 bis 0x38A000), das nicht
  übernommen ist. Spielablauf, Wertung je Würfel, Stufenwerte, Töne und die Belohnung sind selbst festgelegt; eine
  Belohnung im Hauptspiel für den Highscore ist im Programm nicht zu finden
- Öffner, Truhe, Bälle: Schwingwinkel, Öffnungsdauer, Reichweite und Ballphysik (Schwerkraft, Reibung, Rückprall)
  sind selbst festgelegt; die Positionen und Achsen stammen aus den Daten
- Timer-Stufen 60 und 120 Minuten sowie „aus“ (Original: 8,5 Stunden)
- Geräusche: Zuordnung aus den Aufrufen des Programms (Tonlistennummer minus 10); Schrittgeräusche gibt es nicht,
  weil das Programm keinen nachprüfbaren Schrittaufruf enthält (die Töne um 0x35BF00 gehören zu Partikeleffekten)
- Dekoration: Uhrzeiger laufen mit der Spielzeit, Pflanzen und Jalousien (`AI_rocker`) schwanken um zwei Grad
- Das Gewinn-Video läuft, sobald alle Aufgaben erledigt sind; danach geht das Spiel weiter

## Offen

- `AI_ANIM`: In keinem Level ist ein Animationsname gesetzt, es gibt nichts zu spielen
- Odies Zustände 3 bis 5 (Schnüffeln, Fußabdruck, Fressen): Sie brauchen Knochen (`AI_PROJECTILEBONE`) und
  Fußabdruck-Objekte (`foot%d`), die in keiner `.ape` der Disc vorkommen
- Originalgetreue Minispiel-Regeln (siehe oben)
- Controller wurden nicht mit echter Hardware erprobt
- Getestet ist nur die europäische Fassung
## Grenzen

Wo etwas selbst festgelegt wurde, steht das in [WORLD_ARCHITECTURE.md](WORLD_ARCHITECTURE.md).
Der Probelauf (`garfield_inspect`) beweist Erreichbarkeit mit den hiesigen Bewegungswerten, nicht dass sich
das Original genauso spielt.
