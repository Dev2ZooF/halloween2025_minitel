////////////////////////////////////////////////////////////////////////
/*
   Minitel1B_Hard - Démo - Version du 17 mars 2023 à 14h45
   Copyright 2016, 2023 - Eric Sérandour
   https://entropie.org/3615/
   
   Documentation utilisée :
   Spécifications Techniques d'Utilisation du Minitel 1B
   http://543210.free.fr/TV/stum1b.pdf
   
////////////////////////////////////////////////////////////////////////
   
   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program. If not, see <http://www.gnu.org/licenses/>.
*/
////////////////////////////////////////////////////////////////////////


////////////////////////////////////////////////////////////////////////

// DEBUT DU PROGRAMME

////////////////////////////////////////////////////////////////////////

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Minitel1B_Hard.h>  // Voir https://github.com/eserandour/Minitel1B_Hard
// On n'utilise pas la bibliothèque SoftwareSerial.

#include <vector>

/*********** CONFIG ***********/
#define WIFI_SSID        "MON_RESEAU_WIFI"
#define WIFI_PASSWORD    "MON_MOT_DE_PASSE"

#define MQTT_HOST        "MON_BROKER_MQTT"
#define MQTT_PORT        1883
#define MQTT_CLIENT_ID   "Minitel"

// Topic à écouter (JSON entrant)
#define MQTT_SUB_IDENTITY   "minitel/identite"
#define MQTT_SUB_ANALYSIS   "minitel/analyses"

#define WIFI_TEXT "WiFi"
#define MQTT_TEXT "MQTT"

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32)  // Pour ESP32
// Le troisième port série matériel de l'ESP32 (Serial2 / U2RXD U2TXD)
// est utilisé pour la connexion avec le Minitel.
Minitel minitel(Serial2);
#else  // Pour ATmega 1284P ou ATmega 2560 notamment
// Le deuxième port série matériel de l'ATMega (Serial1 / RXD1 TXD1)
// est utilisé pour la connexion avec le Minitel.
Minitel minitel(Serial1);
#endif

enum MinitelState {
  MINITEL_DISCONNECTED_WIFI,
  MINITEL_DISCONNECTED_MQTT,
  MINITEL_DISPLAY_IDENTITE,
  MINITEL_DISPLAY_ANALYSES,
  MINITEL_WAIT_FOR_PROMPT,
  MINITEL_IDLE,
  MINITEL_POWERED_OFF
};

enum MinitelView {
  VIEW_DISCONNECTED_WIFI,
  VIEW_DISCONNECTED_MQTT,
  VIEW_SPLASHSCREEN,
  VIEW_IDENTITE,
  VIEW_ANALYSES,
  NO_VIEW
};

enum PromptAction {
  NONE,
  ACTION_NEXT_PAGE,
  ACTION_QUIT
};

MinitelState minitelState = MINITEL_DISCONNECTED_WIFI;
MinitelState previousState = MINITEL_DISCONNECTED_WIFI;
MinitelView view = VIEW_DISCONNECTED_WIFI;
PromptAction promptAction = NONE;

std::vector<String> messages;
String name;
String dateNaissance;
String occupation;
int currentPage = 0;

int lastPoweredCheck = 0;

////////////////////////////////////////////////////////////////////////

void setup() {
  // Le premier port série matériel de l'ATMega (Serial / RXD0 TXD0)
  // ou de l'ESP32 (Serial / U0RXD U0TXD) est utilisé pour la connexion
  // avec le PC.
  Serial.begin(9600);

  randomSeed(analogRead(A0));

  // Pour le cas où on utilise le shield 3615 avec une Arduino Mega 2560,
  // on relie avec un fil les broches 8 et 19 d'un côté et 9 et 18 de l'autre.
  // Les 2 broches 8 et 9 du shield 3615 sont dès lors respectivement reroutées
  // vers les broches 19 (RX1) et 18 (TX1).
  // Afin que les broches 8 et 9 de la carte Arduino ne perturbent pas
  // ce reroutage, on les définit comme des entrées.
  // pinMode(8,INPUT);
  // pinMode(9,INPUT);

  minitel.changeSpeed(minitel.searchSpeed());
  minitel.echo(false);
  minitel.noCursor();

  mqtt.setBufferSize(1024);

}

////////////////////////////////////////////////////////////////////////

void loop() {
  int key = minitel.getKeyCode();
  int now = millis();

  // Vérifier l'alimentation du minitel seulement si ça n'a pas été effectué dans les 5 dernières secondes
  bool checkPowerCooldown = now - lastPoweredCheck < 5000;
  if (!checkPowerCooldown) {
    lastPoweredCheck = now;
  }

  // Vérifie si le minitel est alimenté
  if (checkPowerCooldown && minitelState != MINITEL_POWERED_OFF || minitel.currentSpeed() > 0) {
    if (minitelState != MINITEL_WAIT_FOR_PROMPT) {
      if (minitelState == MINITEL_POWERED_OFF) {
        switchState(MINITEL_IDLE);
        minitel.echo(false);
        minitel.noCursor();
        currentPage = 0;
        Serial.println("Minitel powered on");
      }

      if (!mqtt.connected()) {
        Serial.println("MQTT disconnected");
        switchState(MINITEL_DISCONNECTED_MQTT);
      }

      if (WiFi.status() != WL_CONNECTED) {
        Serial.println("WiFi disconnected");
        switchState(MINITEL_DISCONNECTED_WIFI);
      }
    }

    switch (minitelState) {
      case MINITEL_DISCONNECTED_WIFI:
        connectWiFi();
        break;

      case MINITEL_DISCONNECTED_MQTT:
        connectMQTT();
        break;

      case MINITEL_DISPLAY_IDENTITE:
        if (view != VIEW_IDENTITE) {
          displayId();
        }
        break;

      case MINITEL_DISPLAY_ANALYSES:
        if (view != VIEW_ANALYSES) {
          displayAnalyse();
        }
        break;

      case MINITEL_WAIT_FOR_PROMPT:
        if (key != 0 && promptAction != NONE) {
          minitel.noCursor();
          switch (promptAction) {
            case ACTION_NEXT_PAGE:
              currentPage++;
              switchState(MINITEL_DISPLAY_ANALYSES);
              break;
            case ACTION_QUIT:
              currentPage = 0;
              promptAction = NONE;
              switchState(MINITEL_IDLE);
              break;
          }
        }
        break;

      case MINITEL_IDLE:
          if (view != VIEW_SPLASHSCREEN) {
            displaySplashScreen();
          }
          mqtt.loop();
        break;

      case MINITEL_POWERED_OFF:
        view = NO_VIEW;
        break;
    }
  } else {
    if (minitelState != MINITEL_POWERED_OFF) {
      switchState(MINITEL_POWERED_OFF);
      Serial.println("Minitel powered off");
    }
    view = NO_VIEW;
  }

  delay(minitelState != MINITEL_WAIT_FOR_PROMPT ? 100 : 30);
}

////////////////////////////////////////////////////////////////////////

static String minitelStateString(MinitelState state) {
  switch (state) {
    case MINITEL_DISCONNECTED_WIFI:
      return "MINITEL_DISCONNECTED_WIFI";
    case MINITEL_DISCONNECTED_MQTT:
      return "MINITEL_DISCONNECTED_MQTT";
    case MINITEL_DISPLAY_IDENTITE:
      return "MINITEL_DISPLAY_IDENTITE";
    case MINITEL_DISPLAY_ANALYSES:
      return "MINITEL_DISPLAY_ANALYSES";
    case MINITEL_WAIT_FOR_PROMPT:
      return "MINITEL_WAIT_FOR_PROMPT";
    case MINITEL_IDLE:
      return "MINITEL_IDLE";
    case MINITEL_POWERED_OFF:
      return "MINITEL_POWERED_OFF";
  }
}

static void switchState(MinitelState newState) {
  Serial.print("Switching state from ");
  Serial.print(minitelStateString(minitelState));
  Serial.print(" to ");
  Serial.println(minitelStateString(newState));
  previousState = minitelState;
  minitelState = newState;
}

/*********** WIFI ***********/
static void connectWiFi() {
  Serial.print("WiFi: connexion à "); Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  uint32_t t0 = millis();
  if (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.println(".");
    if (millis() - t0 > 20000) { // 20s timeout
      Serial.println("\nWiFi: échec de la connexion...");
    }
    if (view != VIEW_DISCONNECTED_WIFI) {
      displayDisconnected(WIFI_TEXT);
    }
    delay(1500);
  } else {
    Serial.print("\nWiFi OK, IP = "); Serial.println(WiFi.localIP());
    switchState(MINITEL_DISCONNECTED_MQTT);
  }
}

/*********** MQTT ***********/
static void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  // Ignorer si le minitel n'est pas prêt à recevoir un message MQTT
  if (minitelState != MINITEL_IDLE) {
    Serial.println("Minitel not ready to process MQTT messages");
    return;
  }

  // Copie payload en String (ajoute '\0')
  String jsonStr;
  jsonStr.reserve(length + 1);
  for (unsigned int i = 0; i < length; i++) jsonStr += (char)payload[i];

  Serial.print("MQTT IN [");
  Serial.print(topic);
  Serial.print("] ");
  Serial.println(jsonStr);

  // Parse JSON
  // Dimensionne le document (mesuré pour un message simple). Ajuste si tu ajoutes des champs.
  StaticJsonDocument<1024> doc;
  DeserializationError err = deserializeJson(doc, jsonStr);
  if (err) {
    Serial.print("JSON error: ");
    Serial.println(err.c_str());
    return;
  }

  name = doc["name"] | "";
  dateNaissance = doc["dateNaissance"] | "";
  occupation = doc["occupation"] | "";

  messages.clear();
  String message = doc["message"];

  int start = 0;
  int end = message.indexOf('|');
  while (end != -1) {
    messages.push_back(message.substring(start, end));
    start = end + 1;
    end = message.indexOf('|', start);
  }
  messages.push_back(message.substring(start));

  if (strcmp(topic, MQTT_SUB_IDENTITY) == 0) {
    switchState(MINITEL_DISPLAY_IDENTITE);
  } else if (strcmp(topic, MQTT_SUB_ANALYSIS) == 0) {
    switchState(MINITEL_DISPLAY_ANALYSES);
  }
}

static void connectMQTT() {
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);

  // Last Will (optionnel) : signale la déconnexion
  StaticJsonDocument<128> will;
  will["status"] = "offline";
  char willBuf[128];
  size_t willLen = serializeJson(will, willBuf, sizeof(willBuf));

  if (!mqtt.connected()) {
    Serial.println("MQTT: connexion à "); Serial.print(MQTT_HOST); Serial.print(":"); Serial.println(MQTT_PORT);
    if (mqtt.connect(MQTT_CLIENT_ID, "", "", "minitel/status", 0, true, willBuf)) {
      Serial.println("MQTT: connecté");
      mqtt.publish("minitel/status", "{\"status\":\"online\"}", true); // retained
      mqtt.subscribe(MQTT_SUB_IDENTITY);
      mqtt.subscribe(MQTT_SUB_ANALYSIS);
      Serial.println("MQTT: subscriptions ->");
      Serial.println(" - " MQTT_SUB_IDENTITY);
      Serial.println(" - " MQTT_SUB_ANALYSIS);
      switchState(previousState != MINITEL_DISCONNECTED_WIFI ? previousState : MINITEL_IDLE);
    } else {
      Serial.print("MQTT: échec, rc="); Serial.println(mqtt.state());
      if (view != VIEW_DISCONNECTED_MQTT) {
        displayDisconnected(MQTT_TEXT);
      }
      delay(1500);
    }
  }
}

////////////////////////////////////////////////////////////////////////

void writeInbounds(const String &message, int startx, int starty, int xmin, int xmax) {
  // --- Text
  minitel.newXY(startx, starty);
  
  int col = xmin;
  int newLine = 0;

  const int length = message.length();
  int i = 0;

  while (i < length) {
    if (message[i] == '\n') {
      newLine++;
      col = xmin;
      minitel.newXY(col, starty + newLine);
      i++;
      continue;
    }

    if (message[i] == '\t') {
      minitel.graphicMode();
      minitel.graphic(0x0b001000);
      minitel.textMode();
      col++;
      if (col > xmax) {
        col = xmin;
        newLine++;
      }
      i++;
      continue;
    }

    while(message[i] == ' ') i++;
    if (i >= length) break;

    int j = i;
    while (j < length && message[j] != ' ' && message[j] != '\n' && message[j] != '\t') j++;
    int wordlen = j - i;

    bool needSpace = (col > xmin);

    int remainingSpace = xmax - col + 1;

    if ((needSpace ? 1 : 0) + wordlen <= remainingSpace) {
      if (needSpace) {
        minitel.print(" ");
        col++;
      }
      minitel.print(message.substring(i, j));
      col += wordlen;
    } else {
      if (col > xmin) {
        newLine++;
        col = xmin;
        minitel.newXY(col, starty + newLine);
        remainingSpace = xmax - xmin;
      }

      if (wordlen > remainingSpace) {
        int k = 0;
        while(k < wordlen) {
          int take = (wordlen - k > remainingSpace ? remainingSpace : (wordlen - k));
          minitel.print(message.substring(i + k, i + k + take));
          col = xmin + take - 1;
          k += take;
          if (k < wordlen) {
            newLine++;
            col = xmin;
            minitel.newXY(col, starty + newLine);
          }
        }
      } else {
        minitel.print(message.substring(i, j));
        col = xmin + wordlen -1;
      }
    }

    i = j;
    while (i < length && message[i] == ' ') i++;
  }
}

void waitForKeyPrompt(const String& promptMessage, int startx, int starty, PromptAction action) {
  // Afficher le message
  minitel.newXY(startx, starty);
  minitel.cursor();
  minitel.print(promptMessage);

  // Vider d'éventuelles touches résiduelles
  while (minitel.getKeyCode() != 0) {
    delay(10);
  }

  switchState(MINITEL_WAIT_FOR_PROMPT);
  view = NO_VIEW;
  promptAction = action;
}

void drawTitleFrame(String title) {

  // --- géométrie du cadre
  const int x1 = 1, y1 = 1;
  const int x2 = 40, y2 = 6;

  const byte FULL = 0b111111;


  // --- Frame
  minitel.newXY(x1, y1);
  minitel.graphicMode();

  // ligne du haut
  minitel.graphic(FULL);
  minitel.repeat(x2 - x1); // répète le dernier caractère posé

  // ligne du bas
  minitel.newXY(x1, y2);
  minitel.graphicMode();
  minitel.graphic(FULL);
  minitel.repeat(x2 - x1);

  // côtés
  for (int y = y1 + 1; y < y2; y++) {
    minitel.newXY(x1, y);
    minitel.graphicMode();
    minitel.graphic(FULL);
    minitel.newXY(x2, y);
    minitel.graphicMode();
    minitel.graphic(FULL);
  }

  // --- Text
  minitel.newXY(4, 3);
  minitel.attributs(DOUBLE_GRANDEUR);
  minitel.print(title);
  minitel.attributs(GRANDEUR_NORMALE);
}

void drawResultatsFrame(int starty) {
  // --- géométrie du cadre
  const int x1 = 2, y1 = starty;
  const int x2 = 39, y2 = 23;

  const byte BOTTOMLINE = 0b001100;
  const byte TOPLINE = 0b110000;
  const byte LEFTLINE = 0b101010;
  const byte RIGHTLINE = 0b010101;

  const byte TOPLEFTCORNER = 0b100000;
  const byte TOPRIGHTCORNER = 0b010000;
  const byte BOTTOMLEFTCORNER = 0b001010;
  const byte BOTTOMRIGHTCORNER = 0b000101;


  // --- Frame

  // ligne du haut
  minitel.newXY(x1, y1);
  minitel.graphicMode();
  minitel.graphic(BOTTOMRIGHTCORNER);
  minitel.graphic(BOTTOMLINE);
  minitel.repeat(1);
  minitel.textMode();
  minitel.attributs(DOUBLE_LARGEUR);
  minitel.attributs(INVERSION_FOND);
  minitel.print("Résultats");
  minitel.attributs(FOND_NORMAL);
  minitel.attributs(GRANDEUR_NORMALE);
  minitel.graphicMode();
  minitel.graphic(BOTTOMLINE);
  minitel.repeat((x2-1) - (x1+1) - 20);
  minitel.graphic(BOTTOMLEFTCORNER);
  
  // ligne du bas
  minitel.newXY(x1, y2);
  minitel.graphicMode();
  minitel.graphic(TOPRIGHTCORNER);
  minitel.graphic(TOPLINE);
  minitel.repeat((x2-1) - (x1+1));
  minitel.graphic(TOPLEFTCORNER);

  // côtés
  for (int y = y1 + 1; y < y2; y++) {
    minitel.newXY(x1, y);
    minitel.graphicMode();
    minitel.graphic(RIGHTLINE);
    minitel.newXY(x2, y);
    minitel.graphicMode();
    minitel.graphic(LEFTLINE);
  }
}

void drawIdFrame(String title, int x1, int y1, int x2, int y2) {
  // --- géométrie du cadre

  const byte BOTTOMLINE = 0b111111;
  const byte TOPLINE = 0b110000;
  const byte LEFTLINE = 0b101010;
  const byte RIGHTLINE = 0b010101;

  const byte TOPLEFTCORNER = 0b100000;
  const byte TOPRIGHTCORNER = 0b010000;
  const byte BOTTOMLEFTCORNER = 0b101010;
  const byte BOTTOMRIGHTCORNER = 0b010101;


  // --- Frame

  // ligne du haut
  minitel.newXY(x1, y1);
  minitel.graphicMode();
  minitel.graphic(BOTTOMRIGHTCORNER);
  minitel.graphic(BOTTOMLINE);
  minitel.textMode();
  minitel.attributs(DOUBLE_LARGEUR);
  minitel.attributs(INVERSION_FOND);
  minitel.print(title);
  minitel.attributs(FOND_NORMAL);
  minitel.attributs(GRANDEUR_NORMALE);
  minitel.graphicMode();
  minitel.graphic(BOTTOMLINE);
  minitel.repeat((x2-1) - (x1+1) - (title.length()*2 + 1)); // répète le dernier caractère posé
  minitel.graphic(BOTTOMLEFTCORNER);
  
  // ligne du bas
  minitel.newXY(x1, y2);
  minitel.graphicMode();
  minitel.graphic(TOPRIGHTCORNER);
  minitel.graphic(TOPLINE);
  minitel.repeat((x2-1) - (x1+1)); // répète le dernier caractère posé
  minitel.graphic(TOPLEFTCORNER);

  // côtés
  for (int y = y1 + 1; y < y2; y++) {
    minitel.newXY(x1, y);
    minitel.graphicMode();
    minitel.graphic(RIGHTLINE);
    minitel.newXY(x2, y);
    minitel.graphicMode();
    minitel.graphic(LEFTLINE);
  }
}

void playWaitingText() {
  minitel.cursor();
  minitel.newXY(3, 8);
  minitel.print("Analyse en cours..");
  for (int i=0; i<3; i++) {
    minitel.print(".");
    delay(random(700, 2001));
  }
  for (int i=0; i<6; i++) {
    minitel.print(".");
    delay(random(300, 1001));
  }
  for (int i=0; i<8; i++) {
    minitel.print(".");
    delay(random(150, 401));
  }
  minitel.noCursor();
  minitel.newXY(3,9);
  minitel.bip();
  minitel.print("Analyse terminée.");
}

void displayAnalyse() {
  minitel.newScreen();
  view = VIEW_ANALYSES;

  drawTitleFrame("Analyse");
  if (currentPage == 0) {
    playWaitingText();
  }

  drawResultatsFrame(currentPage == 0 ? 11 : 8);
  writeInbounds(messages[currentPage], 4, currentPage == 0 ? 13 : 10, 4, 37);
  if (currentPage < messages.size() - 1) {
    waitForKeyPrompt("Lire la suite...", 1, 24, ACTION_NEXT_PAGE);
  } else {
    waitForKeyPrompt("Appuyer sur une touche pour quitter...", 1, 24, ACTION_QUIT);
  }
}

void displayId() {
  minitel.newScreen();
  view = VIEW_IDENTITE;

  drawTitleFrame("Carte d'identité");

  drawIdFrame("Etat civil", 2, 8, 39, 14);
  minitel.newXY(3, 10);
  minitel.attributs(DEBUT_LIGNAGE);
  minitel.print(" Nom :");
  minitel.attributs(FIN_LIGNAGE);
  minitel.print(" " + name);
  minitel.newXY(3, 11);
  minitel.attributs(DEBUT_LIGNAGE);
  minitel.print(" Date de naissance :");
  minitel.attributs(FIN_LIGNAGE);
  minitel.print(" " + dateNaissance);
  minitel.newXY(3, 12);
  minitel.attributs(DEBUT_LIGNAGE);
  minitel.print(" Occupation :");
  minitel.attributs(FIN_LIGNAGE);
  minitel.print(" " + occupation);
  
  drawIdFrame("Casier judiciaire", 2, 15, 39, 23);
  // writeInbounds("Arrêté pour manifestations bruy\n-antes en faveur de la défense des animaux.Présidente de la OOF (Orang Outan Foundation).\nA surveiller !", 4, 17, 4, 37);
  writeInbounds(messages[0], 4, 17, 4, 37);

  waitForKeyPrompt("Appuyer sur une touche pour quitter...", 1, 24, ACTION_QUIT);
}

void displayDisconnected(const String& message) {
  minitel.newScreen();
  if (message == WIFI_TEXT) {
    view = VIEW_DISCONNECTED_WIFI;
  } else if (message == MQTT_TEXT) {
    view = VIEW_DISCONNECTED_MQTT;
  }

  minitel.newXY(17, 10);
  minitel.attributs(DOUBLE_GRANDEUR);
  minitel.print(message);
  minitel.newXY(9, 13);
  minitel.attributs(DOUBLE_GRANDEUR);
  minitel.print("disconnected");
  minitel.attributs(GRANDEUR_NORMALE);
}

void displaySplashScreen() {
  minitel.newScreen();
  view = VIEW_SPLASHSCREEN;

  const byte FULL = 0b111111;

  minitel.newXY(3,3);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(34);
  
  minitel.newXY(3,4);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.repeat(33);
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  
  minitel.newXY(3,5);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  minitel.newXY(37,5);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);

  minitel.newXY(3,6);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  minitel.newXY(6,6);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(3);
  minitel.newXY(13,6);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(17,6);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(22,6);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(3);
  minitel.newXY(28,6);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(32,6);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(3);
  minitel.newXY(37,6);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);

  minitel.newXY(3,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  minitel.newXY(6,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(10,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.newXY(12,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(15,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.newXY(17,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(23,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(27,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(30,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.newXY(32,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(37,7);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);

  minitel.newXY(3,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  minitel.newXY(6,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(10,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.newXY(12,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(15,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.newXY(17,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(23,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(27,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(32,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(3);
  minitel.newXY(37,8);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);

  minitel.newXY(3,9);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  minitel.newXY(6,9);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(3);
  minitel.newXY(12,9);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(15,9);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.newXY(17,9);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(23,9);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(27,9);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(32,9);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(37,9);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);

  minitel.newXY(3,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  minitel.newXY(6,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(12,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(15,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.newXY(17,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(23,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(27,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(30,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.newXY(32,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(37,10);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);

  minitel.newXY(3,11);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  minitel.newXY(6,11);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(13,11);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(17,11);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(3);
  minitel.newXY(22,11);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(3);
  minitel.newXY(28,11);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.graphic(FULL);
  minitel.newXY(32,11);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(3);
  minitel.newXY(37,11);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  
  minitel.newXY(3,12);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  minitel.newXY(37,12);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);

  minitel.newXY(3,13);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_BLANC);
  minitel.graphic(FULL);
  minitel.repeat(34);
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);

  minitel.newXY(4,14);
  minitel.graphicMode();
  minitel.attributs(CARACTERE_CYAN);
  minitel.graphic(FULL);
  minitel.repeat(34);

  minitel.textMode();
  minitel.attributs(CARACTERE_BLANC);

  minitel.newXY(6, 17);
  minitel.attributs(DOUBLE_GRANDEUR);
  minitel.print("Analyses");
  minitel.newXY(19, 19);
  minitel.attributs(DOUBLE_GRANDEUR);
  minitel.print("&");
  minitel.newXY(18, 21);
  minitel.attributs(DOUBLE_GRANDEUR);
  minitel.print("Identités");
  minitel.attributs(GRANDEUR_NORMALE);
}

////////////////////////////////////////////////////////////////////////

