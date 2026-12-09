#include "game/ui_text.h"

#include <array>

namespace garfield::game {
namespace {

// Reihenfolge der Spalten wie in enum Language: en, de, fr, es, it, nl.
using Row = std::array<std::string_view, kLanguageCount>;

constexpr std::array<Row, static_cast<std::size_t>(Ui::Count)> kTexts{{
    {"Continue", "Weiterspielen", "Continuer", "Continuar", "Continua", "Doorgaan"},
    {"New Game", "Neues Spiel", "Nouvelle partie", "Nueva partida", "Nuova partita", "Nieuw spel"},
    {"Resume", "Zurück zum Spiel", "Reprendre", "Volver al juego", "Riprendi", "Hervatten"},
    {"Save Game", "Spiel speichern", "Sauvegarder", "Guardar partida", "Salva partita", "Spel opslaan"},
    {"Load Game", "Spiel laden", "Charger", "Cargar partida", "Carica partita", "Spel laden"},
    {"Options", "Optionen", "Options", "Opciones", "Opzioni", "Opties"},
    {"Task List", "Aufgabenliste", "Liste des tâches", "Lista de tareas", "Elenco compiti", "Takenlijst"},
    {"Main Menu", "Hauptmenü", "Menu principal", "Menú principal", "Menu principale", "Hoofdmenu"},
    {"Quit", "Beenden", "Quitter", "Salir", "Esci", "Afsluiten"},
    {"Back", "Zurück", "Retour", "Atrás", "Indietro", "Terug"},
    {"Language", "Sprache", "Langue", "Idioma", "Lingua", "Taal"},
    {"House Timer", "Haus-Timer", "Minuteur", "Temporizador", "Timer di casa", "Huistimer"},
    {"Original (8.5 h)", "Original (8,5 Std.)", "Original (8 h 30)", "Original (8,5 h)", "Originale (8,5 h)",
     "Origineel (8,5 uur)"},
    {"60 minutes", "60 Minuten", "60 minutes", "60 minutos", "60 minuti", "60 minuten"},
    {"120 minutes", "120 Minuten", "120 minutes", "120 minutos", "120 minuti", "120 minuten"},
    {"Free play", "Freies Spiel", "Jeu libre", "Juego libre", "Gioco libero", "Vrij spelen"},
    {"Speedrun Mode", "Speedrun-Modus", "Mode speedrun", "Modo speedrun", "Modalità speedrun", "Speedrun-modus"},
    {"Graphics", "Grafik", "Graphismes", "Gráficos", "Grafica", "Grafisch"},
    {"Original PS2", "Original PS2", "PS2 d'origine", "PS2 original", "PS2 originale", "Originele PS2"},
    {"HD Remaster", "HD-Remaster", "Remaster HD", "Remaster HD", "Remaster HD", "HD-remaster"},
    {"PS2 Retro CRT", "PS2-Retro-Röhre", "Rétro cathodique", "Retro CRT", "Retrò CRT", "Retro CRT"},
    {"Music Volume", "Musiklautstärke", "Volume musique", "Volumen música", "Volume musica", "Muziekvolume"},
    {"Sound Volume", "Effektlautstärke", "Volume effets", "Volumen efectos", "Volume effetti", "Geluidsvolume"},
    {"On", "An", "Oui", "Sí", "Sì", "Aan"},
    {"Off", "Aus", "Non", "No", "No", "Uit"},
    {"Game saved", "Spiel gespeichert", "Partie sauvegardée", "Partida guardada", "Partita salvata",
     "Spel opgeslagen"},
    {"Game loaded", "Spiel geladen", "Partie chargée", "Partida cargada", "Partita caricata", "Spel geladen"},
    {"No saved game", "Kein Spielstand", "Aucune sauvegarde", "No hay partida", "Nessun salvataggio",
     "Geen opgeslagen spel"},
    {"Keys", "Schlüssel", "Clés", "Llaves", "Chiavi", "Sleutels"},
    {"Jigsaw pieces", "Puzzleteile", "Pièces de puzzle", "Piezas", "Tessere", "Puzzelstukjes"},
    {"Tidied", "Aufgeräumt", "Rangés", "Ordenado", "Riordinati", "Opgeruimd"},
    {"Carrying", "Dabei", "Sur vous", "Llevas", "In tasca", "Bij je"},
    {"Jon is home! Time is up.", "Jon ist zurück! Die Zeit ist um.", "Jon est rentré ! Temps écoulé.",
     "¡Jon ha vuelto! Se acabó el tiempo.", "Jon è tornato! Tempo scaduto.", "Jon is thuis! De tijd is om."},
    {"Time left", "Restzeit", "Temps restant", "Tiempo restante", "Tempo rimasto", "Resterende tijd"},
    {"Everything done!", "Alles geschafft!", "Tout est fait !", "¡Todo hecho!", "Tutto fatto!", "Alles klaar!"},
    {"Best", "Bestzeit", "Record", "Récord", "Record", "Record"},
    {"New best time!", "Neue Bestzeit!", "Nouveau record !", "¡Nuevo récord!", "Nuovo record!", "Nieuw record!"},
    {"All tasks", "Alle Aufgaben", "Toutes les tâches", "Todas las tareas", "Tutti i compiti", "Alle taken"},
    {"All 60 pieces", "Alle 60 Teile", "Les 60 pièces", "Las 60 piezas", "Tutte le 60 tessere",
     "Alle 60 stukjes"},
    {"Lasagna", "Lasagne", "Lasagnes", "Lasaña", "Lasagne", "Lasagne"},
    {"Door unlocked", "Tür aufgeschlossen", "Porte déverrouillée", "Puerta abierta", "Porta sbloccata",
     "Deur van slot"},
    {"The door is locked", "Die Tür ist abgeschlossen", "La porte est fermée à clé", "La puerta está cerrada",
     "La porta è chiusa a chiave", "De deur zit op slot"},
    {"Use", "Benutzen", "Utiliser", "Usar", "Usa", "Gebruiken"},
    {"Vacuum", "Staubsauger", "Aspirateur", "Aspiradora", "Aspirapolvere", "Stofzuiger"},
    {"Talk", "Ansprechen", "Parler", "Hablar", "Parla", "Praten"},
    {"The lasagna is complete!", "Die Lasagne ist fertig!", "Les lasagnes sont prêtes !",
     "¡La lasaña está lista!", "La lasagna è pronta!", "De lasagne is klaar!"},
    {"Jigsaw boards", "Puzzle-Bretter", "Plateaux de puzzle", "Tableros", "Tavole puzzle", "Puzzelborden"},
    {"Controls", "Steuerung", "Commandes", "Controles", "Comandi", "Besturing"},
    {"WASD move  Mouse look  Space jump  E use  F vacuum  Esc menu",
     "WASD laufen  Maus schauen  Leertaste springen  E benutzen  F saugen  Esc Menü",
     "ZQSD/WASD bouger  Souris regarder  Espace sauter  E utiliser  F aspirer  Échap menu",
     "WASD mover  Ratón mirar  Espacio saltar  E usar  F aspirar  Esc menú",
     "WASD muovi  Mouse guarda  Spazio salta  E usa  F aspira  Esc menu",
     "WASD lopen  Muis kijken  Spatie springen  E gebruiken  F zuigen  Esc menu"},
    {"Pad: sticks move/look  A jump  X use  RT vacuum  Start menu",
     "Pad: Sticks laufen/schauen  A springen  X benutzen  RT saugen  Start Menü",
     "Manette : sticks bouger/regarder  A sauter  X utiliser  RT aspirer  Start menu",
     "Mando: sticks mover/mirar  A saltar  X usar  RT aspirar  Start menú",
     "Pad: levette muovi/guarda  A salta  X usa  RT aspira  Start menu",
     "Pad: sticks lopen/kijken  A springen  X gebruiken  RT zuigen  Start menu"},
    {"Video game", "Videospiel", "Jeu vidéo", "Videojuego", "Videogioco", "Videospel"},
    {"Easy", "Leicht", "Facile", "Fácil", "Facile", "Makkelijk"},
    {"Normal", "Normal", "Normal", "Normal", "Normale", "Normaal"},
    {"Hard", "Schwer", "Difficile", "Difícil", "Difficile", "Moeilijk"},
    {"High scores", "Highscores", "Meilleurs scores", "Mejores puntuaciones", "Punteggi migliori", "Highscores"},
    {"No scores yet", "Noch keine Einträge", "Pas encore de scores", "Aún sin puntuaciones",
     "Ancora nessun punteggio", "Nog geen scores"},
    {"Score", "Punkte", "Score", "Puntos", "Punti", "Score"},
    {"Enter your name", "Name eingeben", "Entrez votre nom", "Introduce tu nombre", "Inserisci il nome",
     "Voer je naam in"},
    {"A/D or arrows move  W rotate  S drop  Esc exit", "A/D oder Pfeile bewegen  W drehen  S fallen lassen  Esc beenden",
     "A/D ou flèches bouger  W tourner  S chute  Échap quitter", "A/D o flechas mover  W girar  S caer  Esc salir",
     "A/D o frecce muovi  W ruota  S cadi  Esc esci", "A/D of pijltjes bewegen  W draaien  S vallen  Esc stoppen"},
    {"New high score!", "Neuer Highscore!", "Nouveau meilleur score !", "¡Nueva mejor puntuación!",
     "Nuovo record!", "Nieuwe highscore!"},
}};

}  // namespace

std::string_view uiText(Language language, Ui id) {
    return kTexts[static_cast<std::size_t>(id)][static_cast<std::size_t>(language)];
}

}  // namespace garfield::game
