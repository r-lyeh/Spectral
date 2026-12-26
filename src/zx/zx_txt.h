// important: list must be sorted
// right column text must be shorter than text in left column

const char* es2en[][2] = { 
    {"ABAJO","DOWN"},
    {"ABORTA","ABORT"},
    {"ABORTAR","ABORT"},
    {"ARRIBA","UP"},
    {"BOMBA","BOMB"},
    {"COGER","PICK"},
    {"COMENZAR","START"},
    {"CONTROLES","CONTROLS"},
    {"CURSORES","CURSOR"},
    {"DEFINIR","DEFINE"},
    {"DERECHA","RIGHT"},
    {"DISPARO","FIRE"},
    {"EMPEZAR","START"},
    {"FUEGO","FIRE"},
    {"INSTRUCCIONES","INSTRUCTIONS"},
    {"IZQUIERDA", "LEFT"},
    {"JUEGO","GAME"},
    {"JUGAR","PLAY"},
    {"PAUSA","PAUSE"},
    {"PULSA UNA TECLA", "PRESS ANY KEY"},
    {"REDEFINIR", "DEFINE"},
    {"REINICIA","RESET"},
    {"REINICIAR", "RESET"},
    {"SALTAR","JUMP"},
    {"SALTO","JUMP"},
    {"TECLADO","KEYPAD"}, // ~"KEYBOARD"
    {"TECLAS","KEYS"},
    //{"USAR", "USE"},
    {"VIDAS","LIFES"},
};

const char* it2en[][2] = { 
    {"ANNULLA","ABORT"},
    {"BOMBA","BOMB"},
    {"CONTROLLI","CONTROLS"},
    {"CURSORI","CURSOR"},
    {"DEFINISCI","DEFINE"},
    {"DESTRA","RIGHT"},
    {"FUOCO","FIRE"},
    {"GIOCA","GAME"},
    {"GIOCA","PLAY"},
    {"GIU","DWN"}, // ~"DOWN"
    {"INIZIA","START"},
    {"ISTRUZIONI","TUTORIAL"}, // ~"INSTRUCTIONS"
    {"PAUSA","PAUSE"},
    {"PREMI UN TASO","PRESS ANY KEY"},
    {"RACCOGLI","PICK"},
    {"RIDEFINISCI","DEFINE"},
    {"RIPARTI","RESET"},
    {"SALTA","JUMP"},
    {"SALTO","JUMP"},
    {"SINISTRA","LEFT"},
    {"SPARO","FIRE"},
    {"SU","UP"},
    {"TASTI","KEYS"},
    {"TASTIERA","KEYBOARD"},
    {"USA","USE"},
    {"VITE","LIFE"}, // ~"LIFES"
};

// any of these languages -> en. used by translate().
// - texts are patched in place, so English ones cannot be longer. they get spaces at the end. hence DWN, LIFE, HELP...
// - words that mean something else in another language are not in here
// - capital letters only. "abajo" and "Abajo" are found as well. no accents: there are none in the ROM font
const char* any2en[][2] = {
    // es
    {"ABAJO","DOWN"}, {"ABORTAR","ABORT"}, {"AGACHARSE","CROUCH"}, {"ARRIBA","UP"}, {"BAJAR","DOWN"}, {"BOMBA","BOMB"},
    {"CARGANDO","LOADING"}, {"COGER","PICK"}, {"COMENZAR","START"}, {"CONTINUAR","CONTINUE"}, {"CONTROLES","CONTROLS"},
    {"CUALQUIER TECLA","ANY KEY"}, {"CURSORES","CURSOR"}, {"DEFINIR","DEFINE"}, {"DEJAR","DROP"}, {"DERECHA","RIGHT"},
    {"DISPARAR","FIRE"}, {"DISPARO","FIRE"}, {"DOS JUGADORES","TWO PLAYERS"}, {"EFECTOS","EFFECTS"}, {"EMPEZAR","START"},
    {"ENERGIA","ENERGY"}, {"ENHORABUENA","WELL DONE"}, {"ESPACIO","SPACE"}, {"FELICIDADES","WELL DONE"},
    {"FIN DE JUEGO","GAME OVER"}, {"FIN DEL JUEGO","GAME OVER"}, {"FUEGO","FIRE"}, {"INSTRUCCIONES","INSTRUCTIONS"},
    {"IZQUIERDA","LEFT"}, {"JUEGO","GAME"}, {"JUGADOR","PLAYER"}, {"JUGADORES","PLAYERS"}, {"JUGAR","PLAY"},
    {"LISTO","READY"}, {"MUNICION","AMMO"}, {"MUSICA","MUSIC"}, {"NIVEL","LEVEL"}, {"OPCION","OPTION"},
    {"OPCIONES","OPTIONS"}, {"PAUSA","PAUSE"}, {"PREPARADO","READY"}, {"PULSA","PRESS"}, {"PULSE","PRESS"},
    {"PULSAR","PRESS"}, {"PULSA UNA TECLA","PRESS ANY KEY"}, {"PULSE UNA TECLA","PRESS ANY KEY"}, {"PUNTOS","POINTS"},
    {"PUNTUACION","SCORE"}, {"REDEFINIR","DEFINE"}, {"REDEFINIR TECLAS","REDEFINE KEYS"}, {"REINICIA","RESET"},
    {"REINICIAR","RESET"}, {"SALIR","EXIT"}, {"SALTA","JUMP"}, {"SALTAR","JUMP"}, {"SALTO","JUMP"}, {"SONIDO","SOUND"},
    {"SUBIR","CLIMB"}, {"TECLA","KEY"}, {"TECLADO","KEYPAD"}, {"TECLAS","KEYS"}, {"TIEMPO","TIME"},
    {"UN JUGADOR","ONE PLAYER"}, {"USAR","USE"}, {"VELOCIDAD","SPEED"}, {"VIDA","LIFE"}, {"VIDAS","LIVES"},
    // pt
    {"BAIXO","DOWN"}, {"CARREGANDO","LOADING"}, {"CIMA","UP"}, {"COMECAR","START"}, {"DIREITA","RIGHT"}, {"ESPACO","SPACE"},
    {"ESQUERDA","LEFT"}, {"FIM DE JOGO","GAME OVER"}, {"FIM DO JOGO","GAME OVER"}, {"FOGO","FIRE"}, {"INSTRUCOES","HELP"},
    {"JOGADOR","PLAYER"}, {"JOGADORES","PLAYERS"}, {"JOGAR","PLAY"}, {"JOGO","GAME"}, {"OPCOES","OPTION"},
    {"PONTOS","POINTS"}, {"PONTUACAO","SCORE"}, {"PRIMA UMA TECLA","PRESS ANY KEY"}, {"PRIMA QUALQUER TECLA","PRESS ANY KEY"},
    {"PULAR","JUMP"}, {"QUALQUER TECLA","ANY KEY"}, {"SAIR","EXIT"}, {"TIRO","FIRE"}, {"VELOCIDADE","SPEED"},
    // it
    {"ABORTA","ABORT"}, {"ALTO","UP"}, {"ANNULLA","ABORT"}, {"BASSO","DOWN"}, {"CARICAMENTO","LOADING"},
    {"CONTROLLI","CONTROLS"}, {"CURSORI","CURSOR"}, {"DEFINISCI","DEFINE"}, {"DESTRA","RIGHT"}, {"ESCI","EXIT"},
    {"FINE PARTITA","GAME OVER"}, {"FUOCO","FIRE"}, {"GIOCA","PLAY"}, {"GIOCATORE","PLAYER"}, {"GIOCATORI","PLAYERS"},
    {"GIOCO","GAME"}, {"GIU","DWN"}, {"INIZIA","START"}, {"ISTRUZIONI","TUTORIAL"}, {"LIVELLO","LEVEL"},
    {"OPZIONI","OPTIONS"}, {"PREMI UN TASTO","PRESS ANY KEY"}, {"PREMI UN TASO","PRESS ANY KEY"}, {"PUNTEGGIO","SCORE"},
    {"PUNTI","SCORE"}, {"RACCOGLI","PICK"}, {"RIDEFINISCI","REDEFINE"}, {"RIPARTI","RESET"}, {"SINISTRA","LEFT"},
    {"SPARO","FIRE"}, {"SPAZIO","SPACE"}, {"SU","UP"}, {"SUONO","SOUND"}, {"TASTI","KEYS"}, {"TASTIERA","KEYBOARD"},
    {"TASTO","KEY"}, {"TEMPO","TIME"}, {"USA","USE"}, {"VELOCITA","SPEED"}, {"VITE","LIFE"},
    // fr
    {"APPUYEZ","PRESS"}, {"APPUYEZ SUR UNE TOUCHE","PRESS ANY KEY"}, {"BAS","DWN"}, {"CHARGEMENT","LOADING"},
    {"CLAVIER","KEYS"}, {"COMMENCER","START"}, {"DEBUT","START"}, {"DROITE","RIGHT"}, {"ESPACE","SPACE"},
    {"FIN DE PARTIE","GAME OVER"}, {"GAUCHE","LEFT"}, {"HAUT","UP"}, {"JOUER","PLAY"}, {"JOUEUR","PLAYER"},
    {"JOUEURS","PLAYERS"}, {"MUSIQUE","MUSIC"}, {"NIVEAU","LEVEL"}, {"PARTIE","GAME"}, {"QUITTER","QUIT"}, {"SAUT","JUMP"},
    {"SAUTER","JUMP"}, {"TEMPS","TIME"}, {"TIRER","FIRE"}, {"TOUCHE","KEY"}, {"TOUCHES","KEYS"}, {"VIES","LIFE"},
    {"VITESSE","SPEED"},
    // de
    {"ANLEITUNG","HELP"}, {"BELIEBIGE TASTE","ANY KEY"}, {"DRUECKE","PRESS"}, {"DRUECKEN","PRESS"},
    {"EINE TASTE DRUECKEN","PRESS ANY KEY"}, {"ENDE","QUIT"}, {"FEUER","FIRE"}, {"GESCHWINDIGKEIT","SPEED"}, {"HOCH","UP"},
    {"LEBEN","LIVES"}, {"LEERTASTE","SPACE"}, {"LINKS","LEFT"}, {"MUSIK","MUSIC"}, {"OBEN","UP"}, {"PUNKTE","POINTS"},
    {"RECHTS","RIGHT"}, {"RUNTER","DOWN"}, {"SPIEL","GAME"}, {"SPIEL STARTEN","START GAME"}, {"SPIELEN","PLAY"},
    {"SPIELENDE","GAME OVER"}, {"SPIELER","PLAYER"}, {"SPRINGEN","JUMP"}, {"SPRUNG","JUMP"}, {"STUFE","LEVEL"},
    {"TASTATUR","KEYBOARD"}, {"TASTE","KEY"}, {"TASTEN","KEYS"}, {"UNTEN","DOWN"}, {"ZEIT","TIME"},
    // pl
    {"CZAS","TIME"}, {"DEFINIOWANIE","DEFINE"}, {"DOL","DWN"}, {"DOWOLNY KLAWISZ","ANY KEY"}, {"GORA","UP"}, {"GRAJ","PLAY"},
    {"INSTRUKCJA","HELP"}, {"KLAWIATURA","KEYBOARD"}, {"KLAWISZ","KEY"}, {"KLAWISZE","KEYS"}, {"KONIEC","QUIT"},
    {"KONIEC GRY","GAME OVER"}, {"LEWO","LEFT"}, {"LEWY","LEFT"}, {"MUZYKA","MUSIC"}, {"NACISNIJ","PRESS"},
    {"NOWA GRA","NEW GAME"}, {"OGIEN","FIRE"}, {"POZIOM","LEVEL"}, {"PRAWO","RIGHT"}, {"PRAWY","RIGHT"}, {"PUNKTY","POINTS"},
    {"SKOK","JUMP"}, {"SPACJA","SPACE"}, {"STRZAL","FIRE"}, {"WCISNIJ","PRESS"}, {"ZYCIA","LIVES"},
    // cs,sk
    {"DEFINUJ","DEFINE"}, {"DOLE","DOWN"}, {"DOLEVA","LEFT"}, {"DOLU","DOWN"}, {"DOPRAVA","RIGHT"}, {"HORE","UP"},
    {"HRAT","PLAY"}, {"HUDBA","MUSIC"}, {"KLAVES","KEYS"}, {"KLAVESA","KEY"}, {"KLAVESNICA","KEYBOARD"},
    {"KLAVESNICE","KEYBOARD"}, {"KLAVESY","KEYS"}, {"KONEC","QUIT"}, {"KONEC HRY","GAME OVER"}, {"KONIEC HRY","GAME OVER"},
    {"LIBOVOLNOU KLAVESU","ANY KEY"}, {"MEZERA","SPACE"}, {"MEZERNIK","SPACE"}, {"NAHORE","UP"}, {"NAHORU","UP"},
    {"NAVOD","HELP"}, {"NOVA HRA","NEW GAME"}, {"OHEN","FIRE"}, {"OVLADANI","CONTROLS"}, {"OVLADANIE","CONTROLS"},
    {"PALBA","FIRE"}, {"STISKNI","PRESS"}, {"STLAC","PRESS"}, {"STRELBA","FIRE"}, {"UROVEN","LEVEL"}, {"VLAVO","LEFT"},
    {"VLEVO","LEFT"}, {"VPRAVO","RIGHT"}, {"ZIVOTU","LIVES"}, {"ZIVOTY","LIVES"},
    // hr,sr,sl
    {"BILO KOJU TIPKU","ANY KEY"}, {"BODOVI","SCORE"}, {"DESNO","RIGHT"}, {"DOLJE","DOWN"}, {"GOR","UP"}, {"GORE","UP"},
    {"IGRA","GAME"}, {"IGRAJ","PLAY"}, {"KRAJ IGRE","GAME OVER"}, {"LEVO","LEFT"}, {"LIJEVO","LEFT"}, {"PRITISNI","PRESS"},
    {"PUCAJ","FIRE"}, {"PUCANJ","FIRE"}, {"STRELJAJ","FIRE"}, {"TASTATURA","KEYBOARD"}, {"TIPKA","KEY"}, {"TIPKE","KEYS"},
    {"TIPKOVNICA","KEYBOARD"}, {"VATRA","FIRE"}, {"ZIVOTI","LIVES"},
    // hu
    {"BALRA","LEFT"}, {"FEL","UP"}, {"JATEK","GAME"}, {"JOBBRA","RIGHT"}, {"UGRAS","JUMP"},
    // ru (latin letters)
    {"OGON","FIRE"}, {"VNIZ","DOWN"}, {"VVERH","UP"}, {"VWERH","UP"},
};
