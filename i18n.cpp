#include "i18n.h"
#include "pet.h"        // MED_COUNT
#include "move_names.h"
#include <Preferences.h>
#include "nvsinfo.h"   // logKeyFailure(): the lang setting write was silent

Lang gLang = LANG_DEFAULT;
static_assert(LANG_COUNT == MOVE_NAME_LANG_COUNT, "move-name language order must match Lang");

// Tabla de cadenas [idioma][id]. Sin acentos ni enes: la fuente bitmap del
// firmware no los tiene (por eso el espanol ya iba "Esta", "bano", etc.).
static const char *const STRINGS[LANG_COUNT][STR_COUNT] = {
  // ---------------- ES ----------------
  {
    "Esta evolucionando!", "Nam nam!", "Le gusta!", "Tiene hambre!", "Necesita un bano!",
    "Esta agotado...", "Esta triste...", "Esta rellenito...", "Es SHINY!!", "Esta feliz",
    "GRACIAS! Hasta siempre", "Se ha escapado...", "Adios! Se despide...",
    "HUEVO", "Huevo legendario!?", "Huevo raro!", "Toca el huevo...", "Se mueve!", "Esta a punto!",
    "%u/%u",   // v13q r2: after a Poke Ball glyph (drawDexCount), never the word
    "%s%s Nv.%u",
    "Soltar a %s?", "SI", "NO",
    "%u GOLPES", "FUERZA +%u", "NUEVO RECORD!", "RECORD: %u", "APORREA RAPIDO!",
    "PUNTOS: %u", "Que felicidad!", "+felicidad",
    "AJUSTAR HORA", "HORA", "MIN", "desliza abajo: cancelar", "Idioma",
    "MEDALLA!", "GENIAL!", "RACHA %u DIAS!",
    "RACHA %u  rec %u", "VIN", "BAYA ???", "BAYA ROJA", "BAYA AZUL", "BAYA VERDE",
    "%s   EDAD %lud", "toca el nombre: renombrar",
    "COMBATE", "FUE", "DEF", "VEL", "PES", "ENTRENAR FUERZA",
    "MEDALLAS %d/%d", "toca: volver",
    "NOMBRE:", "toca para volver",
    "COM", "FEL", "ENE", "LIM",
    "REC %u",
    "PROGRESO", "Nv.%u", "%u min para Nv.%u", "EVOLUCION", "Forma final",
    "Listo para evolucionar!", "Sube todo a 40 para evolucionar",
    "Evoluciona en %u niv.", "Descuidos: %u",
    "SON ON", "SON OFF",
    "EVOLUCIONAR", "%s quiere decirte algo...", "%s se siente abandonado...",
    "Evolucionar?", "Mantener forma", "Despedirse?", "Despedirse", "Quedaros juntos",
    "ELIGE TU INICIAL",
    "Sin sprites", "Cargalos en la SD",
    "PS", "IV %u",
    "MENU", "AJUSTES", "CERRAR", "GRUPO %u/6", "EQUIPO", "vacio", "%s se une al equipo!", "EQUIPO LLENO: ELIGE A QUIEN SUSTITUIR", "Dejarlo ir",
    "STATS", "ENTRENAR", "FUERZA", "VELOCIDAD", "DEFENSA", "Sube sola si esta a gusto",
    "MOVIMIENTOS", "- vacio -", "ELIGE MOVIMIENTO", "Toca para cambiar", "POT %u", "ESTADO",
    "%s QUIERE APRENDER", "No aprender",
    "%s usa %s", "Es muy eficaz!", "No es muy eficaz...", "No le afecta...",
    "%s ha fallado!", "Golpe critico!", "%s se debilita!", "Se ha herido!",
    "%s: %s", "PARALISIS", "QUEMADURA", "VENENO", "DORMIDO", "CONGELADO", "CONFUSION",
    "HAS GANADO!", "Has perdido...",
    "%s saca a %s", "Adelante, %s!", "LIGA", "MEDALLAS %u/8", "ENTRENADOR", "VELOCIDAD +%u", "toca: cambiar avatar", "%u en total", "NORMAL", "DIFICIL",
 "ELEGIDOS %u/%u", "LUCHAR", "BLOQUEADO", "GRUPO", "%s derrotado!", "MEDALLA NUEVA!", "VOL %u", "CAJA %u/%u", "CAMBIAR: ELIGE HUECO", "CAJA", "TRAER", "solo con un huevo", "COMBATE LAN", "CREAR", "UNIRSE", "buscando...", "listo!", "version distinta", "crear o unirse", "rival: %u mons", "el rival se fue", "esperando al rival...", "OTRA VEZ", "HUIR", "de que region viene el huevo", "%s +%u", "ya no puede entrenar mas", "ELIGE TU REGION", "RETIRAR", "Retirarla ya?", "la siguiente evoluciona un dia mas tarde", "evoluciona un dia mas tarde",   "FALTA PACK", "SOLTAR", "se va para siempre", "AL EQUIPO", "no se unira a tu equipo",
    "MOCHILA", "MOCHILA VACIA", "VAMOS", "Aparece un %s salvaje!", "%s ha huido!",
    "Has escapado!", "No has podido escapar!", "Lanzas una %s", "%s capturado!", "Se ha soltado!",
    "Usas %s", "No ha hecho nada", "Encuentras %s!", "CRIAR A ESTE", "CRIANDO",
    "SALIR", "Salir de la lucha?",
    "vencido: %u vez", "vencido: %u veces", "perdiste: %u vez", "perdiste: %u veces",
    "BAZAR", "1 paso = $1", "tus pasos de toda la vida: %lu", "Wallet: $%lu", "Comprar %s?", "COSTE: $%lu", "QUIEN ERES?", "VOLVER", "Termina aqui primero", "YO", "GRUPO", "CASA", "CAMPO", "BAZAR", "LIGA", "DEX", "Seguro de verdad?", "LISTO", "VOLUMEN", "HORA %02d:%02d", "A QUIEN CAMBIO?", "Buenos dias!", "Buenos dias, %s!", "Buenas tardes, %s!", "Buenas noches, %s!", "Te eche de menos, %s!", "%s! Tengo hambre!", "%s, esto esta sucio...", "Jugamos, %s?", "Hola %s!", "%s ha vuelto!", "Yupi, %s!", "Hola otra vez, %s!", "Eres mi mejor amigo, %s!", "Buenas tardes!", "Buenas noches!", "Te eche de menos!", "Tengo hambre!", "Esto esta sucio...", "Jugamos?", "Hola!", "Has vuelto!", "Yupi!", "Hola otra vez!", "Eres mi mejor amigo!", "DESLIZA ABAJO O TOCA", "HUIR?", "CAMBIO", "GIMNASIO", "ENLACE", "OK", "CAPTURADO!", "+1 %s", "Dia %u con %s!", "Dia %u juntos!", "Mi mejor amigo, %s!", "%s, que sucio...", "EQUIPO", },
  // ---------------- EN ----------------
  {
    "Evolving!", "Yum yum!", "It likes it!", "It's hungry!", "Needs a bath!",
    "Worn out...", "Feeling sad...", "A bit chubby...", "It's SHINY!!", "It's happy",
    "THANKS! Farewell", "It ran away...", "Bye! Waving goodbye...",
    "EGG", "Legendary egg!?", "Rare egg!", "Tap the egg...", "It moves!", "Almost there!",
    "%u/%u",   // v13q r2: after a Poke Ball glyph (drawDexCount), never the word
    "%s%s Lv.%u",
    "Release %s?", "YES", "NO",
    "%u HITS", "STR +%u", "NEW RECORD!", "BEST: %u", "HIT FAST!",
    "SCORE: %u", "So much fun!", "+happiness",
    "SET TIME", "HOUR", "MIN", "swipe down: cancel", "Lang",
    "MEDAL!", "AWESOME!", "%u DAY STREAK!",
    "STREAK %u  best %u", "BOND", "BERRY ???", "RED BERRY", "BLUE BERRY", "GREEN BERRY",
    "%s   AGE %lud", "tap name: rename",
    "BATTLE", "ATK", "DEF", "SPD", "WGT", "TRAIN STRENGTH",
    "MEDALS %d/%d", "tap: back",
    "NAME:", "tap to go back",
    "FOOD", "JOY", "ENE", "HYG",
    "BEST %u",
    "PROGRESS", "Lv.%u", "%u min to Lv.%u", "EVOLUTION", "Final form",
    "Ready to evolve!", "All needs >=40 to evolve",
    "Evolves in %u lv.", "Slip-ups: %u",
    "SND ON", "SND OFF",
    "EVOLVE!", "%s wants to tell you...", "%s feels abandoned...",
    "Evolve?", "Keep form", "Say goodbye?", "Goodbye", "Stay together",
    "CHOOSE YOUR STARTER",
    "No sprites", "Load them onto the SD",
    "HP", "IV %u",
    "MENU", "SETTINGS", "CLOSE", "PARTY %u/6", "PARTY", "empty", "%s joined the party!", "PARTY FULL: PICK WHO TO REPLACE", "Let it go",
    "STATS", "TRAINING", "STRENGTH", "SPEED", "DEFENCE", "Grows on its own when happy",
    "MOVES", "- empty -", "CHOOSE A MOVE", "Tap a slot to change", "PWR %u", "STATUS",
    "%s WANTS TO LEARN", "Do not learn",
    "%s used %s", "Super effective!", "Not very effective...", "It had no effect...",
    "%s missed!", "Critical hit!", "%s fainted!", "It hurt itself!",
    "%s: %s", "PARALYSED", "BURNED", "POISONED", "ASLEEP", "FROZEN", "CONFUSED",
    "YOU WIN!", "You lost...",
    "%s sends out %s", "Go, %s!", "GYMS", "BADGES %u/8", "TRAINER",
 "SPEED +%u", "tap: change avatar", "%u earned in all", "EASY", "HARD", "CHOSEN %u/%u", "FIGHT", "LOCKED", "PARTY", "%s defeated!", "NEW BADGE!", "VOL %u", "BOX %u/%u", "SWAP: PICK A SLOT", "BOX", "BRING BACK", "only while an egg waits", "LAN BATTLE", "HOST", "JOIN", "searching...", "ready!", "different version", "host or join", "rival: %u mons", "the rival left", "waiting for the rival...", "AGAIN", "RUN", "where this egg comes from", "%s +%u", "trained as far as it can go", "CHOOSE A REGION", "RETIRE", "Retire it early?", "the next one evolves a day later", "evolves a day later",
   "NEEDS PACK", "RELEASE", "gone for good", "TO PARTY", "it won't join your party",
    "BAG", "BAG EMPTY", "GO", "A wild %s appeared!", "%s fled!",
    "You got away!", "You could not get away!", "You threw a %s", "%s was caught!", "It broke free!",
    "Used %s", "It had no effect", "Found %s!", "RAISE THIS ONE", "RAISING",
    "QUIT", "Leave the battle?",
    "defeated: %u time", "defeated: %u times", "lost to: %u time", "lost to: %u times",
    "MART", "1 step = $1", "your lifetime step count: %lu", "Wallet: $%lu", "Buy %s?", "COST: $%lu", "WHO ARE YOU?", "BACK", "Finish here first", "ME", "PARTY", "HOME", "WILD", "MART", "GYMS", "DEX", "Really sure?", "DONE", "VOLUME", "TIME %02d:%02d", "REPLACE WHO?", "Good morning!", "Good morning, %s!", "Good afternoon, %s!", "Good evening, %s!", "Missed you, %s!", "%s! I'm hungry!", "%s, it's messy here...", "Let's play, %s!", "Hi %s!", "%s is back!", "Yay, %s!", "Hello again, %s!", "You're my best friend, %s!", "Good afternoon!", "Good evening!", "I missed you!", "I'm hungry!", "It's messy here...", "Let's play!", "Hi there!", "You're back!", "Yay!", "Hello again!", "You're my best friend!", "SWIPE DOWN OR TAP", "RUN AWAY?", "SWAP", "GYM", "LINK", "OK", "CAUGHT!", "+1 %s", "Day %u with %s!", "Day %u together!", "My best friend, %s!", "%s, so messy...", "TEAM", },
  // ---------------- FR ----------------
  {
    "Il evolue!", "Miam miam!", "Il aime ca!", "Il a faim!", "Besoin d'un bain!",
    "Epuise...", "Triste...", "Un peu rond...", "C'est SHINY!!", "Il est content",
    "MERCI! Adieu", "Il s'est enfui...", "Au revoir!",
    "OEUF", "Oeuf legendaire!?", "Oeuf rare!", "Touche l'oeuf...", "Il bouge!", "Presque la!",
    "%u/%u",   // v13q r2: after a Poke Ball glyph (drawDexCount), never the word
    "%s%s Niv.%u",
    "Relacher %s?", "OUI", "NON",
    "%u COUPS", "FORCE +%u", "NOUVEAU RECORD!", "RECORD: %u", "FRAPPE VITE!",
    "SCORE: %u", "Trop bien!", "+bonheur",
    "REGLER L'HEURE", "HEURE", "MIN", "glisse bas: annuler", "Langue",
    "MEDAILLE!", "SUPER!", "SERIE %u JOURS!",
    "SERIE %u  rec %u", "LIEN", "BAIE ???", "BAIE ROUGE", "BAIE BLEUE", "BAIE VERTE",
    "%s   AGE %lud", "touche le nom: renommer",
    "COMBAT", "ATQ", "DEF", "VIT", "PDS", "ENTRAINER FORCE",
    "MEDAILLES %d/%d", "touche: retour",
    "NOM:", "touche pour revenir",
    "NOUR", "JOIE", "ENE", "HYG",
    "REC %u",
    "PROGRES", "Niv.%u", "%u min pour Niv.%u", "EVOLUTION", "Forme finale",
    "Pret a evoluer!", "Tout a 40 pour evoluer",
    "Evolue dans %u niv.", "Negligences: %u",
    "SON ON", "SON OFF",
    "EVOLUER", "%s veut te parler...", "%s se sent abandonne...",
    "Evoluer?", "Garder forme", "Dire adieu?", "Adieu", "Rester ensemble",
    "CHOISIS TON STARTER",
    "Pas de sprites", "Charge-les sur la SD",
    "PV", "IV %u",
    "MENU", "REGLAGES", "FERMER", "TEAM %u/6", "EQUIPE", "vide", "%s rejoint l'equipe!", "EQUIPE PLEINE: QUI REMPLACER?", "Le laisser partir",
    "STATS", "ENTRAINEMENT", "FORCE", "VITESSE", "DEFENSE", "Monte seule s'il est heureux",
    "CAPACITES", "- vide -", "CHOISIS UNE CAPACITE", "Touche pour changer", "PUI %u", "STATUT",
    "%s VEUT APPRENDRE", "Ne pas apprendre",
    "%s utilise %s", "Tres efficace!", "Peu efficace...", "Aucun effet...",
    "%s a rate!", "Coup critique!", "%s est K.O.!", "Il se blesse!",
    "%s: %s", "PARALYSIE", "BRULURE", "POISON", "ENDORMI", "GELE", "CONFUSION",
    "GAGNE!", "Perdu...",
    "%s envoie %s", "Vas-y, %s!", "ARENES", "BADGES %u/8", "DRESSEUR", "VITESSE +%u", "touche: changer d'avatar", "%u au total", "NORMAL", "DIFFICILE", "CHOISIS %u/%u", "COMBATTRE", "VERROUILLE", "TEAM", "%s vaincu!", "NOUVEAU BADGE!", "VOL %u", "BOITE %u/%u", "ECHANGER: CHOISIS", "BOITE", "RAMENER", "seulement avec un oeuf", "COMBAT LAN", "CREER", "REJOINDRE", "recherche...", "pret!", "version differente", "creer ou rejoindre", "rival: %u mons", "le rival est parti", "en attente du rival...", "ENCORE", "FUIR", "d ou vient cet oeuf", "%s +%u", "ne peut plus progresser", "CHOISIS TA REGION", "RETIRER", "Retirer maintenant?", "le suivant evolue un jour plus tard", "evolue un jour plus tard",
   "PACK REQUIS", "RELACHER", "parti pour de bon", "A L EQUIPE", "ne rejoindra pas l equipe",
    "SAC", "SAC VIDE", "ALLER", "Un %s sauvage apparait!", "%s a fui!",
    "Tu as pris la fuite!", "Impossible de fuir!", "Tu lances une %s", "%s est capture!", "Il s est libere!",
    "Tu utilises %s", "Aucun effet", "Tu trouves %s!", "ELEVER CELUI-CI", "EN ELEVAGE",
    "QUITTER", "Quitter le combat?",
    "vaincu: %u fois", "vaincu: %u fois", "perdu contre: %u fois", "perdu contre: %u fois",
    "MART", "1 pas = $1", "tes pas de toute la vie: %lu", "Wallet: $%lu", "Acheter %s?", "COUT: $%lu", "QUI ES-TU?", "RETOUR", "Termine ici d'abord", "MOI", "TEAM", "NID", "HERBE", "MART", "ARENE", "DEX", "Vraiment sur?", "FINI", "VOLUME", "HEURE %02d:%02d", "QUI REMPLACER?", "Bonjour!", "Bonjour, %s!", "Bon apres-midi, %s!", "Bonsoir, %s!", "Tu m'as manque, %s!", "%s! J'ai faim!", "%s, c'est sale ici...", "On joue, %s?", "Salut %s!", "%s est de retour!", "Youpi, %s!", "Re-bonjour, %s!", "Tu es mon meilleur ami, %s!", "Bon apres-midi!", "Bonsoir!", "Tu m'as manque!", "J'ai faim!", "C'est sale ici...", "On joue?", "Salut!", "Te revoila!", "Youpi!", "Re-bonjour!", "Tu es mon meilleur ami!", "GLISSE EN BAS OU TOUCHE", "FUIR?", "ECHANGE", "ARENE", "LIEN", "OK", "ATTRAPE!", "+1 %s", "Jour %u avec %s!", "Jour %u ensemble!", "Mon meilleur ami, %s!", "%s, c'est sale...", "EQUIPE", },
  // ---------------- DE ----------------
  {
    "Entwickelt sich!", "Mampf mampf!", "Gefaellt ihm!", "Hat Hunger!", "Braucht ein Bad!",
    "Erschoepft...", "Traurig...", "Etwas rundlich...", "Es ist SHINY!!", "Es ist froh",
    "DANKE! Lebwohl", "Es ist weg...", "Tschuess! Winkt",
    "EI", "Legendaeres Ei!?", "Seltenes Ei!", "Beruehre das Ei...", "Es bewegt sich!", "Fast soweit!",
    "%u/%u",   // v13q r2: after a Poke Ball glyph (drawDexCount), never the word
    "%s%s Lv.%u",
    "%s freilassen?", "JA", "NEIN",
    "%u TREFFER", "KRAFT +%u", "NEUER REKORD!", "REKORD: %u", "SCHNELL HAUEN!",
    "PUNKTE: %u", "Wie schoen!", "+Freude",
    "ZEIT STELLEN", "STD", "MIN", "runter wischen: abbruch", "Sprache",
    "MEDAILLE!", "TOLL!", "%u TAGE SERIE!",
    "SERIE %u  rek %u", "BND", "BEERE ???", "ROTE BEERE", "BLAUE BEERE", "GRUENE BEERE",
    "%s   ALTER %lud", "Name tippen: umbenennen",
    "KAMPF", "ANG", "VER", "INI", "GEW", "KRAFT TRAINIEREN",
    "MEDAILLEN %d/%d", "tippen: zurueck",
    "NAME:", "tippen zum zurueck",
    "ESS", "FRO", "ENE", "HYG",
    "REK %u",
    "FORTSCHRITT", "Lv.%u", "%u min bis Lv.%u", "ENTWICKLUNG", "Endform",
    "Bereit zur Entwicklung!", "Alles >=40 zur Entwicklung",
    "Entwickelt in %u Lv.", "Patzer: %u",
    "TON AN", "TON AUS",
    "ENTWICKELN", "%s will dir etwas sagen...", "%s fuehlt sich verlassen...",
    "Entwickeln?", "Form behalten", "Abschied?", "Lebwohl", "Zusammen bleiben",
    "WAEHLE DEIN STARTER",
    "Keine Sprites", "Auf die SD laden",
    "KP", "IV %u",
    "MENU", "EINSTELLUNGEN", "SCHLIESSEN", "TEAM %u/6", "TEAM", "leer", "%s kommt ins Team!", "TEAM VOLL: WEN ERSETZEN?", "Ziehen lassen",
    "WERTE", "TRAINING", "STAERKE", "TEMPO", "ABWEHR", "Steigt von selbst bei guter Laune",
    "ATTACKEN", "- leer -", "ATTACKE WAEHLEN", "Tippen zum Aendern", "STK %u", "STATUS",
    "%s WILL LERNEN", "Nicht lernen",
    "%s setzt %s ein", "Sehr effektiv!", "Nicht sehr effektiv...", "Keine Wirkung...",
    "%s hat verfehlt!", "Volltreffer!", "%s wurde besiegt!", "Es verletzt sich!",
    "%s: %s", "PARALYSE", "VERBRANNT", "VERGIFTET", "SCHLAEFT", "GEFROREN", "VERWIRRT",
    "GEWONNEN!", "Verloren...",
    "%s schickt %s", "Los, %s!", "LIGA", "ORDEN %u/8", "TRAINER", "TEMPO +%u", "tippen: Avatar wechseln", "%u insgesamt", "NORMAL", "SCHWER", "GEWAEHLT %u/%u", "KAEMPFEN", "GESPERRT", "TEAM", "%s besiegt!", "NEUER ORDEN!", "LAUT %u", "BOX %u/%u", "TAUSCHEN: WAEHLE", "BOX", "ZURUECK", "nur mit einem Ei", "LAN KAMPF", "HOSTEN", "BEITRETEN", "suche...", "bereit!", "andere Version", "hosten oder beitreten", "Gegner: %u", "der Gegner ist weg", "warte auf den Gegner...", "NOCHMAL", "FLUCHT", "woher dieses Ei kommt", "%s +%u", "kann nicht weiter trainieren", "WAEHLE DEINE REGION", "VERABSCHIEDEN", "Jetzt verabschieden?", "das naechste entwickelt sich einen Tag spaeter", "entwickelt sich einen Tag spaeter",
   "PACK FEHLT", "FREILASSEN", "fuer immer weg", "INS TEAM", "kommt nicht ins team",
    "BEUTEL", "BEUTEL LEER", "LOS", "Ein wildes %s erscheint!", "%s ist geflohen!",
    "Du bist entkommen!", "Flucht gescheitert!", "Du wirfst einen %s", "%s gefangen!", "Es ist entkommen!",
    "%s benutzt", "Keine Wirkung", "%s gefunden!", "DIESES AUFZIEHEN", "WIRD AUFGEZOGEN",
    "VERLASSEN", "Kampf verlassen?",
    "besiegt: %u Mal", "besiegt: %u Mal", "verloren gegen: %u Mal", "verloren gegen: %u Mal",
    "MART", "1 Schritt = $1", "deine schritte insgesamt: %lu", "Wallet: $%lu", "%s kaufen?", "KOSTEN: $%lu", "WER BIST DU?", "ZURUECK", "Erst hier fertig", "ICH", "TEAM", "HEIM", "WILD", "MART", "LIGA", "DEX", "Ganz sicher?", "FERTIG", "LAUT", "ZEIT %02d:%02d", "WEN ERSETZEN?", "Guten Morgen!", "Guten Morgen, %s!", "Guten Tag, %s!", "Guten Abend, %s!", "Hab dich vermisst, %s!", "%s! Ich hab Hunger!", "%s, hier ist es dreckig...", "Lass uns spielen, %s!", "Hallo %s!", "%s ist wieder da!", "Juhu, %s!", "Hallo nochmal, %s!", "Du bist mein bester Freund, %s!", "Guten Tag!", "Guten Abend!", "Hab dich vermisst!", "Ich hab Hunger!", "Hier ist es dreckig...", "Lass uns spielen!", "Hallo!", "Du bist wieder da!", "Juhu!", "Hallo nochmal!", "Mein bester Freund!", "NACH UNTEN ODER TIPPEN", "FLIEHEN?", "TAUSCH", "ARENA", "LINK", "OK", "GEFANGEN!", "+1 %s", "Tag %u mit %s!", "Tag %u zusammen!", "Bester Freund, %s!", "%s, alles dreckig...", "AUSWAHL", },
  // ---------------- IT ----------------
  {
    "Si evolve!", "Gnam gnam!", "Gli piace!", "Ha fame!", "Vuole un bagno!",
    "Esausto...", "Triste...", "Un po' cicciotto...", "E' SHINY!!", "E' felice",
    "GRAZIE! Addio", "E' scappato...", "Ciao! Saluta",
    "UOVO", "Uovo leggendario!?", "Uovo raro!", "Tocca l'uovo...", "Si muove!", "Ci siamo quasi!",
    "%u/%u",   // v13q r2: after a Poke Ball glyph (drawDexCount), never the word
    "%s%s Lv.%u",
    "Liberare %s?", "SI", "NO",
    "%u COLPI", "FORZA +%u", "NUOVO RECORD!", "RECORD: %u", "COLPISCI VELOCE!",
    "PUNTI: %u", "Che gioia!", "+felicita",
    "IMPOSTA ORA", "ORA", "MIN", "scorri giu: annulla", "Lingua",
    "MEDAGLIA!", "GRANDE!", "SERIE %u GIORNI!",
    "SERIE %u  rec %u", "LEG", "BACCA ???", "BACCA ROSSA", "BACCA BLU", "BACCA VERDE",
    "%s   ETA %lud", "tocca il nome: rinomina",
    "LOTTA", "ATT", "DIF", "VEL", "PES", "ALLENA FORZA",
    "MEDAGLIE %d/%d", "tocca: indietro",
    "NOME:", "tocca per tornare",
    "CIB", "GIO", "ENE", "IGI",
    "REC %u",
    "PROGRESSI", "Lv.%u", "%u min per Lv.%u", "EVOLUZIONE", "Forma finale",
    "Pronto a evolvere!", "Tutto a 40 per evolvere",
    "Evolve tra %u liv.", "Disattenzioni: %u",
    "AUD ON", "AUD OFF",
    "EVOLVI", "%s vuole dirti qualcosa...", "%s si sente abbandonato...",
    "Evolvere?", "Mantieni forma", "Salutare?", "Addio", "Restare insieme",
    "SCEGLI L'INIZIALE",
    "Senza sprite", "Caricali sulla SD",
    "PS", "IV %u",
    "MENU", "IMPOSTAZIONI", "CHIUDI", "TEAM %u/6", "SQUADRA", "vuoto", "%s entra in squadra!", "SQUADRA PIENA: CHI SOSTITUIRE?", "Lasciarlo andare",
    "STATS", "ALLENAMENTO", "FORZA", "VELOCITA", "DIFESA", "Sale da sola se sta bene",
    "MOSSE", "- vuoto -", "SCEGLI UNA MOSSA", "Tocca per cambiare", "POT %u", "STATO",
    "%s VUOLE IMPARARE", "Non imparare",
    "%s usa %s", "Superefficace!", "Non molto efficace...", "Nessun effetto...",
    "%s ha mancato!", "Brutto colpo!", "%s e\' esausto!", "Si e ferito!",
    "%s: %s", "PARALISI", "SCOTTATURA", "VELENO", "ADDORMENTATO", "CONGELATO", "CONFUSIONE",
    "HAI VINTO!", "Hai perso...",
    "%s manda %s", "Vai, %s!", "LEGA", "MEDAGLIE %u/8", "ALLENATORE", "VELOCITA +%u", "tocca: cambia avatar", "%u in totale", "NORMALE", "DIFFICILE", "SCELTI %u/%u", "LOTTA", "BLOCCATO", "TEAM", "%s sconfitto!", "NUOVA MEDAGLIA!", "VOL %u", "BOX %u/%u", "SCAMBIA: SCEGLI", "BOX", "RIPORTA", "solo con un uovo", "LOTTA LAN", "CREA", "ENTRA", "ricerca...", "pronto!", "versione diversa", "crea o entra", "rivale: %u mons", "il rivale se n' e andato", "in attesa del rivale...", "ANCORA", "FUGGI", "da quale regione viene l uovo", "%s +%u", "non puo allenarsi oltre", "SCEGLI LA REGIONE", "RITIRARE", "Ritirarla adesso?", "il prossimo evolve un giorno dopo", "evolve un giorno dopo",
   "MANCA PACK", "LIBERA", "via per sempre", "AL GRUPPO", "non entrera nel gruppo",
    "ZAINO", "ZAINO VUOTO", "VAI", "Appare un %s selvatico!", "%s e fuggito!",
    "Sei riuscito a fuggire!", "Non sei riuscito a fuggire!", "Lanci una %s", "%s catturato!", "Si e liberato!",
    "Usi %s", "Nessun effetto", "Trovi %s!", "ALLEVA QUESTO", "IN ALLEVAMENTO",
    "ESCI", "Uscire dalla lotta?",
    "battuto: %u volta", "battuto: %u volte", "perso contro: %u volta", "perso contro: %u volte",
    "MART", "1 passo = $1", "i tuoi passi di sempre: %lu", "Wallet: $%lu", "Comprare %s?", "COSTO: $%lu", "CHI SEI?", "INDIETRO", "Prima finisci qui", "IO", "TEAM", "CASA", "ERBA", "MART", "LEGA", "DEX", "Proprio sicuro?", "FATTO", "VOLUME", "ORA %02d:%02d", "CHI SOSTITUIRE?", "Buongiorno!", "Buongiorno, %s!", "Buon pomeriggio, %s!", "Buonasera, %s!", "Mi sei mancato, %s!", "%s! Ho fame!", "%s, qui e sporco...", "Giochiamo, %s?", "Ciao %s!", "%s e tornato!", "Evviva, %s!", "Ciao di nuovo, %s!", "Sei il mio migliore amico, %s!", "Buon pomeriggio!", "Buonasera!", "Mi sei mancato!", "Ho fame!", "Qui e sporco...", "Giochiamo?", "Ciao!", "Sei tornato!", "Evviva!", "Ciao di nuovo!", "Sei il mio migliore amico!", "SCORRI GIU O TOCCA", "FUGGIRE?", "SCAMBIO", "PALESTRA", "LINK", "OK", "PRESO!", "+1 %s", "Giorno %u con %s!", "Giorno %u insieme!", "Amico del cuore, %s!", "%s, che sporco...", "SQUADRA", },
  // ---------------- PT ----------------
  {
    "Evoluindo!", "Nham nham!", "Ele gosta!", "Esta com fome!", "Precisa de banho!",
    "Exausto...", "Triste...", "Um pouco gordinho...", "E SHINY!!", "Esta feliz",
    "OBRIGADO! Adeus", "Fugiu...", "Tchau! Acena",
    "OVO", "Ovo lendario!?", "Ovo raro!", "Toque no ovo...", "Mexe-se!", "Quase la!",
    "%u/%u",   // v13q r2: after a Poke Ball glyph (drawDexCount), never the word
    "%s%s Niv.%u",
    "Soltar %s?", "SIM", "NAO",
    "%u GOLPES", "FORCA +%u", "NOVO RECORDE!", "RECORDE: %u", "BATA RAPIDO!",
    "PONTOS: %u", "Que alegria!", "+alegria",
    "AJUSTAR HORA", "HORA", "MIN", "deslize baixo: cancelar", "Idioma",
    "MEDALHA!", "OTIMO!", "%u DIAS SEGUIDOS!",
    "SEQ %u  rec %u", "LACO", "BAGA ???", "BAGA VERMELHA", "BAGA AZUL", "BAGA VERDE",
    "%s   IDADE %lud", "toque no nome: renomear",
    "COMBATE", "ATQ", "DEF", "VEL", "PES", "TREINAR FORCA",
    "MEDALHAS %d/%d", "toque: voltar",
    "NOME:", "toque para voltar",
    "COM", "ALE", "ENE", "HIG",
    "REC %u",
    "PROGRESSO", "Niv.%u", "%u min para Niv.%u", "EVOLUCAO", "Forma final",
    "Pronto a evoluir!", "Tudo a 40 para evoluir",
    "Evolui em %u niv.", "Descuidos: %u",
    "SOM ON", "SOM OFF",
    "EVOLUIR", "%s quer dizer-te algo...", "%s sente-se abandonado...",
    "Evoluir?", "Manter forma", "Despedir?", "Adeus", "Ficar juntos",
    "ESCOLHE O INICIAL",
    "Sem sprites", "Carrega-os no SD",
    "PS", "IV %u",
    "MENU", "AJUSTES", "FECHAR", "GRUPO %u/6", "EQUIPA", "vazio", "%s junta-se a equipa!", "EQUIPA CHEIA: QUEM SUBSTITUIR?", "Deixa-lo ir",
    "STATS", "TREINO", "FORCA", "VELOCIDADE", "DEFESA", "Sobe sozinha se estiver bem",
    "GOLPES", "- vazio -", "ESCOLHE UM GOLPE", "Toca para mudar", "POT %u", "ESTADO",
    "%s QUER APRENDER", "Nao aprender",
    "%s usa %s", "Super eficaz!", "Pouco eficaz...", "Nao teve efeito...",
    "%s falhou!", "Acerto critico!", "%s desmaiou!", "Feriu-se!",
    "%s: %s", "PARALISIA", "QUEIMADURA", "VENENO", "A DORMIR", "CONGELADO", "CONFUSAO",
    "GANHASTE!", "Perdeste...",
    "%s envia %s", "Vai, %s!", "LIGA", "MEDALHAS %u/8", "TREINADOR", "VELOCIDADE +%u", "toca: mudar avatar", "%u no total", "NORMAL", "DIFICIL", "ESCOLHIDOS %u/%u", "LUTAR", "BLOQUEADO", "GRUPO", "%s derrotado!", "NOVA MEDALHA!", "VOL %u", "CAIXA %u/%u", "TROCAR: ESCOLHE", "CAIXA", "TRAZER", "so com um ovo", "COMBATE LAN", "CRIAR", "ENTRAR", "a procurar...", "pronto!", "versao diferente", "criar ou entrar", "rival: %u mons", "o rival saiu", "a esperar pelo rival...", "OUTRA VEZ", "FUGIR", "de que regiao vem o ovo", "%s +%u", "ja nao pode treinar mais", "ESCOLHE A REGIAO", "REFORMAR", "Reformar agora?", "o proximo evolui um dia depois", "evolui um dia depois",
   "FALTA PACK", "SOLTAR", "vai para sempre", "A EQUIPA", "nao entrara na equipa",
    "MOCHILA", "MOCHILA VAZIA", "VAMOS", "Um %s selvagem aparece!", "%s fugiu!",
    "Conseguiste fugir!", "Nao conseguiste fugir!", "Lancas uma %s", "%s capturado!", "Escapou!",
    "Usas %s", "Sem efeito", "Encontras %s!", "CRIAR ESTE", "A CRIAR",
    "SAIR", "Sair da luta?",
    "derrotado: %u vez", "derrotado: %u vezes", "perdeste: %u vez", "perdeste: %u vezes",
    "LOJA", "1 passo = $1", "teus passos de sempre: %lu", "Wallet: $%lu", "Comprar %s?", "CUSTO: $%lu", "QUEM ES TU?", "VOLTAR", "Termina aqui primeiro", "EU", "GRUPO", "CASA", "CAMPO", "LOJA", "LIGA", "DEX", "Tens a certeza?", "PRONTO", "VOLUME", "HORA %02d:%02d", "QUEM TROCAR?", "Bom dia!", "Bom dia, %s!", "Boa tarde, %s!", "Boa noite, %s!", "Tive saudades, %s!", "%s! Tenho fome!", "%s, isto esta sujo...", "Vamos brincar, %s?", "Ola %s!", "%s voltou!", "Viva, %s!", "Ola de novo, %s!", "Es o meu melhor amigo, %s!", "Boa tarde!", "Boa noite!", "Tive saudades!", "Tenho fome!", "Isto esta sujo...", "Vamos brincar?", "Ola!", "Voltaste!", "Viva!", "Ola de novo!", "Es o meu melhor amigo!", "DESLIZA PARA BAIXO OU TOCA", "FUGIR?", "TROCA", "GINASIO", "LINK", "OK", "CAPTURADO!", "+1 %s", "Dia %u com %s!", "Dia %u juntos!", "Meu melhor amigo, %s!", "%s, que sujo...", "EQUIPA", },
};

// A medal's ONE name [language][medal] (v13e): the banner, the badge case
// and the card all print this. The case had its own 5-letter labels ("TOP"
// for the banner's "TOP FORM", "Lv10", "7DAYS"), so one medal had two names.
// v13p: the last two are one short word (<= 6 letters) in every language, so
// the case prints them in the normal font -- "TOP FORM" and "IN SHAPE" were
// squeezed. The descriptions below keep the full phrase.
// v13p2 (gate M9): every name is <= 6 characters in every language, so the
// case never squeezes one: 7 DIAS / LAZO, SERIE, 7 TAGE / BAND, SERIE.
// v13p3 (Brian, 2026-12-15): the fully-evolved medal is TOP ("MEDAL! TOP"):
// MAXIMO, TOP, SOMMET, SPITZE, VETTA, TOPO -- the peak, in each language's own
// word. The description keeps what it is for (FINAL FORM).
static const char *const MED_NAME[LANG_COUNT][MED_COUNT] = {
  { "Nv.10", "Nv.25", "Nv.50", "BAYA", "7 DIAS", "LAZO", "MAXIMO", "FUERTE" },
  { "Lv.10", "Lv.25", "Lv.50", "BERRY", "7 DAYS", "BOND", "TOP", "FIT" },
  { "Niv.10", "Niv.25", "Niv.50", "BAIE", "SERIE", "LIEN", "SOMMET", "FORME" },
  { "Lv.10", "Lv.25", "Lv.50", "BEERE", "7 TAGE", "BAND", "SPITZE", "FIT" },
  { "Lv.10", "Lv.25", "Lv.50", "BACCA", "SERIE", "LEGAME", "VETTA", "FORTE" },
  { "Niv.10", "Niv.25", "Niv.50", "BAGA", "SEQ 7", "LACO", "TOPO", "FORTE" },
};
static const char *const MED_DSC[LANG_COUNT][MED_COUNT] = {
  { "NIVEL 10", "NIVEL 25", "NIVEL 50", "BAYA HALLADA",
    "RACHA 7 DIAS", "VINCULO MAX", "FORMA FINAL", "EN FORMA" },
  { "LEVEL 10", "LEVEL 25", "LEVEL 50", "BERRY FOUND",
    "7 DAY STREAK", "MAX BOND", "FINAL FORM", "IN SHAPE" },
  { "NIVEAU 10", "NIVEAU 25", "NIVEAU 50", "BAIE TROUVEE",
    "SERIE 7 JOURS", "LIEN MAX", "FORME FINALE", "EN FORME" },
  { "LEVEL 10", "LEVEL 25", "LEVEL 50", "BEERE GEFUNDEN",
    "7 TAGE SERIE", "MAX BINDUNG", "ENDFORM", "FIT" },
  { "LIVELLO 10", "LIVELLO 25", "LIVELLO 50", "BACCA TROVATA",
    "SERIE 7 GIORNI", "LEGAME MAX", "FORMA FINALE", "IN FORMA" },
  { "NIVEL 10", "NIVEL 25", "NIVEL 50", "BAGA ACHADA",
    "SEQ 7 DIAS", "LACO MAX", "FORMA FINAL", "EM FORMA" },
};

const char *moveName(uint8_t move) {
  if (move >= MOVE_COUNT) move = MV_NONE;
  return MOVE_NAME_TBL[gLang][move];
}

const char *T(StrId id) { return STRINGS[gLang][id]; }
const char *medalName(int i)  { return MED_NAME[gLang][i]; }
const char *medalDesc(int i)  { return MED_DSC[gLang][i]; }

void loadLang() {
  Preferences p;
  p.begin("tamapoke", true);  // solo lectura
  uint8_t v = p.getUChar("lang", LANG_DEFAULT);
  p.end();
  gLang = (v < LANG_COUNT) ? (Lang)v : LANG_DEFAULT;
}

void setLang(Lang l) {
  if (l >= LANG_COUNT) return;
  gLang = l;
  Preferences p;
  p.begin("tamapoke", false);
  if (!p.putUChar("lang", (uint8_t)l)) logKeyFailure("i18n", "lang");
  p.end();
}
