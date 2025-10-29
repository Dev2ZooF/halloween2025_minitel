# Minitel Halloween 2025 - Poste de Police

## 📋 Description du Projet

Ce projet transforme un Minitel en accessoire interactif pour une chasse aux trésors organisée dans le cadre d'Halloween 2025. Le Minitel fait office de **machine d'analyse** et **d'ordinateur de consultation** contenant les informations d'identité et les casiers judiciaires de tous les participants.

Il sera mis à disposition dans ce qui ressemblera à un **poste de police**, créant une ambiance immersive pour les participants.

## 🎯 Contexte

Dans cette chasse aux trésors, les participants peuvent :
- **Consulter des identités** : Afficher des cartes d'identité et casiers judiciaires des personnages
- **Analyser des indices** : Examiner divers objets mystérieux (potions, poils, organes pour autopsie, etc.)

Les informations sont affichées dynamiquement sur le Minitel en fonction des objets NFC scannés par un serveur externe.

## 🛠️ Matériel Requis

### Hardware
- **Minitel 1B** (ou compatible)
- **[Carte ESP32 pour Minitel](https://iodeo.fr/projets/minitel-esp32)** : Carte d'extension spécialisée qui permet la connexion série avec le Minitel et offre :
  - WiFi 2.4GHz
  - Bluetooth BLE 4.1
  - Port USB pour la programmation
  - Alimentation directe depuis le port série du Minitel

### Accessoires NFC
- Cartes d'identité équipées de tags NTAG215
- Indices physiques équipés de tags NTAG215 (fioles, échantillons, etc.)
- Lecteur NFC connecté au serveur Node.js

## 📡 Architecture Système

```
[Objets NFC] 
     ↓
[Lecteur NFC] → [Serveur Node.js] → [Broker MQTT]
                                           ↓
                                    [ESP32 Minitel]
                                           ↓
                                      [Minitel]
```

### Flux de données
1. Un objet NFC (carte d'identité ou indice) est scanné par le lecteur
2. Le serveur Node.js lit les données et publie un message sur le broker MQTT
3. L'ESP32 reçoit le message MQTT et l'affiche sur le Minitel
4. Le Minitel présente les informations de manière stylisée

## 🔧 Installation et Configuration

### Prérequis
Installez les bibliothèques Arduino suivantes via le gestionnaire de bibliothèques :
- `WiFi` (incluse avec ESP32)
- `PubSubClient` (pour MQTT)
- `ArduinoJson` (pour parser les messages JSON)
- `Minitel1B_Hard` : [https://github.com/eserandour/Minitel1B_Hard](https://github.com/eserandour/Minitel1B_Hard)

### Configuration WiFi et MQTT

Modifiez les paramètres de connexion dans le fichier `minitel.ino` (lignes 43-49) :

```cpp
#define WIFI_SSID        "MON_RESEAU_WIFI"
#define WIFI_PASSWORD    "MON_MOT_DE_PASSE"
#define MQTT_HOST        "MON_BROKER_MQTT"
#define MQTT_PORT        1883
```

### Topics MQTT

Le Minitel s'abonne à deux topics :
- `minitel/identite` : Pour afficher les cartes d'identité et casiers judiciaires
- `minitel/analyses` : Pour afficher les résultats d'analyse d'indices

## 📨 Format des Messages MQTT

Les messages doivent être au format JSON :

### Message d'Identité
```json
{
  "name": "Jean Dupont",
  "dateNaissance": "15/10/1985",
  "occupation": "Enquêteur",
  "message": "Casier judiciaire vierge.|Aucun antécédent."
}
```

### Message d'Analyse
```json
{
  "message": "Potion mystérieuse détectée.|Composants : Aconit, Belladone.|Niveau de toxicité : ÉLEVÉ"
}
```

### Structure du champ `message`
- Les pages multiples sont séparées par le caractère `|` (pipe)
- Chaque segment entre `|` représente une page distincte
- Utilisez `\n` pour les retours à la ligne dans une même page
- Utilisez `\t` pour insérer des puces graphiques

## 🎨 Fonctionnalités

### Écran d'Accueil (Splash Screen)
Au démarrage, le Minitel affiche un écran "POLICE" stylisé avec :
- Logo ASCII art "POLICE"
- Sous-titre "Analyses & Identités"
- Attend la réception de messages MQTT

### Affichage des Identités
Quand un message arrive sur `minitel/identite` :
- Affiche un cadre "Carte d'identité"
- Section "État civil" avec nom, date de naissance, occupation
- Section "Casier judiciaire" avec les antécédents
- Invite à appuyer sur une touche pour revenir au menu

### Affichage des Analyses
Quand un message arrive sur `minitel/analyses` :
- Animation "Analyse en cours..." avec points suspensifs progressifs
- Cadre "Résultats" avec le contenu de l'analyse
- Navigation entre les pages multiples si plusieurs résultats
- Retour au menu principal à la fin

## 🔄 Machine à États

Le programme fonctionne avec une machine à états :

| État | Description |
|------|-------------|
| `MINITEL_DISCONNECTED_WIFI` | Tentative de connexion WiFi |
| `MINITEL_DISCONNECTED_MQTT` | Tentative de connexion MQTT |
| `MINITEL_IDLE` | Affichage du splash screen, en attente de messages |
| `MINITEL_DISPLAY_IDENTITE` | Affichage d'une carte d'identité |
| `MINITEL_DISPLAY_ANALYSES` | Affichage des résultats d'analyse |
| `MINITEL_WAIT_FOR_PROMPT` | Attente d'une action utilisateur |
| `MINITEL_POWERED_OFF` | Minitel éteint (détecté automatiquement) |

## 📝 Fonctions Principales

### Connexion et Communication
- `connectWiFi()` : Établit la connexion WiFi
- `connectMQTT()` : Établit la connexion au broker MQTT
- `onMqttMessage()` : Callback pour traiter les messages MQTT entrants

### Affichage
- `displaySplashScreen()` : Écran d'accueil avec logo "POLICE"
- `displayId()` : Affiche une carte d'identité complète
- `displayAnalyse()` : Affiche les résultats d'analyse avec animation
- `displayDisconnected()` : Écran d'erreur de connexion

### Utilitaires Graphiques
- `drawTitleFrame()` : Dessine un cadre de titre stylisé
- `drawIdFrame()` : Dessine un cadre pour les sections d'identité
- `drawResultatsFrame()` : Dessine un cadre pour les résultats d'analyse
- `writeInbounds()` : Gère l'affichage de texte avec retour à la ligne automatique
- `waitForKeyPrompt()` : Affiche un prompt et attend une interaction utilisateur
- `playWaitingText()` : Animation d'attente lors des analyses

## 🔌 Configuration Matérielle

### Connexion Série
L'ESP32 utilise son port série matériel `Serial2` (broches U2RXD et U2TXD) pour communiquer avec le Minitel à 1200 bauds (vitesse par défaut, détectée automatiquement).

### Détection de l'Alimentation
Le programme détecte automatiquement si le Minitel est allumé ou éteint en vérifiant la vitesse de transmission série toutes les 5 secondes.

## 🚀 Déploiement

1. **Connecter** la carte ESP32 au Minitel via le port série DIN
2. **Téléverser** le programme via USB avec l'IDE Arduino
3. **Allumer** le Minitel
4. **Vérifier** que le Minitel se connecte au WiFi et au broker MQTT
5. **Scanner** un objet NFC avec le lecteur connecté au serveur

## 🐛 Débogage

Le programme envoie des informations de diagnostic sur le port série USB (`Serial`) à 9600 bauds :
- État de la connexion WiFi
- État de la connexion MQTT
- Messages MQTT reçus
- Changements d'état de la machine à états
- Détection de l'alimentation du Minitel

Utilisez le moniteur série de l'IDE Arduino pour suivre l'exécution.

## 📚 Ressources

### Documentation Technique
- [Spécifications Minitel 1B (PDF)](http://543210.free.fr/TV/stum1b.pdf)
- [Bibliothèque Minitel1B_Hard](https://github.com/eserandour/Minitel1B_Hard)
- [Carte ESP32 pour Minitel](https://iodeo.fr/projets/minitel-esp32)

### Protocoles Utilisés
- **MQTT** : Protocole de messagerie léger pour IoT
- **JSON** : Format d'échange de données
- **NFC** : Communication en champ proche pour la lecture des tags NTAG215

## 📄 Licence

Ce programme est basé sur le travail d'Eric Sérandour et est distribué sous licence **GNU General Public License v3.0**.

Vous êtes libre de redistribuer et/ou modifier ce programme selon les termes de la licence GPLv3.

## 👥 Crédits

- Code Minitel : Eric Sérandour ([entropie.org/3615](https://entropie.org/3615/))
- Bibliothèque Minitel1B_Hard : Eric Sérandour
- Adaptation Halloween 2025 : Aurélien

## 🎃 Notes pour l'Événement

Pour créer une expérience immersive :
- Placez le Minitel dans un décor de poste de police (bureau, lampe, accessoires)
- Préparez des cartes d'identité visuellement attrayantes avec les tags NFC
- Créez des indices physiques thématiques (fioles étiquetées, échantillons dans des tubes, etc.)
- Assurez-vous que le serveur Node.js et le broker MQTT sont opérationnels avant l'événement
- Testez tous les scénarios d'affichage avant le lancement

**Bon Halloween ! 🎃👻**

Doc rédigée à l'aide de Cursor
