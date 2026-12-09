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
- Tastatur, Maus, XInput- und Windows-Joystick-Gamepads
- Grafik: Original, HD (MSAA, Schatten, Umgebungsverdeckung), Retro
- Launcher: fragt beim ersten Start nach dem Disc-Abbild und entpackt es
- Release-Paket: `tools\package.ps1` baut, testet und packt nach `dist\`, ohne Spieldateien

## Angenähert oder selbst festgelegt

- Sprung, Kamera und Kegel des Staubsaugers; Bewegung der Spinnen und Aufziehfiguren
- Standort von Nermal (aus der Umgebung erschlossen), Countdown des Rennens, Hürden ohne Kollision
- Odie: Abklingzeit nach dem Aufprall; Nermals Bemerkungen (Auslöser selbst gewählt)
- Puzzle: Schnittform aus den Masken, Einrastabstand, Handgeschwindigkeit; Zwischenstände werden nicht gespeichert
- Timer-Stufen 60 und 120 Minuten sowie „aus“ (Original: 8,5 Stunden)
- Geräusche: Zuordnung aus den Aufrufen des Programms (Tonlistennummer minus 10); Schritte und einige Nebengeräusche fehlen
- Dekoration: Uhrzeiger laufen mit der Spielzeit, Pflanzen und Jalousien (`AI_rocker`) schwanken um zwei Grad
- Das Gewinn-Video läuft, sobald alle Aufgaben erledigt sind; danach geht das Spiel weiter

## Offen

- Minispiel auf der Spiel-CD (`VIDGAME.PAK`)
- `AI_OPENER`, `AI_BALL`, `AI_CHEST`, `AI_ANIM` stehen sichtbar da, bewegen sich aber nicht
- Odies übrige Zustände (3 bis 5 der Originalliste)
- Controller wurden nicht mit echter Hardware erprobt
- Getestet ist nur die europäische Fassung
## Grenzen

Wo etwas selbst festgelegt wurde, steht das in [WORLD_ARCHITECTURE.md](WORLD_ARCHITECTURE.md).
Der Probelauf (`garfield_inspect`) beweist Erreichbarkeit mit den hiesigen Bewegungswerten, nicht dass sich
das Original genauso spielt.
