
#include <SoftwareSerial.h>
#include <math.h>

// Communication Arduino - ESP8266
// D10 = RX Arduino (TX ESP8266)
// D11 = TX Arduino (RX ESP8266)
SoftwareSerial esp(10, 11);

// Capteurs
const int PIN_NTC = A0;
const int PIN_HR202 = A1;

// Parametres thermistance NTC
const float R_FIXE = 10000.0;
const float R_NTC = 10000.0;
const float T_NOMINALE = 298.15;
const float BETA = 3950.0;

// Etalonnage HR202 : A REMPLACER
// Mesurer les valeurs ADC a 0% et 100% HR
const int HR202_RAW_AT_0 = 800;
const int HR202_RAW_AT_100 = 200;

// Wi-Fi
const char* SSID = "NOM_WIFI";
const char* PASSWORD = "MOT_DE_PASSE";

// ThingSpeak
const char* API_KEY = "VOTRE_CLE_API";

// Delai entre les transmissions
const unsigned long INTERVALLE = 20000;
unsigned long dernierEnvoi = 0;

// Attendre une reponse de l'ESP8266
bool attendre(String cible, unsigned long timeout) {
  unsigned long debut = millis();
  String reponse = "";

  while (millis() - debut < timeout) {
    while (esp.available()) {
      char c = esp.read();
      reponse += c;

      if (reponse.indexOf(cible) >= 0) {
        return true;
      }
    }
  }

  Serial.println("Reponse ESP8266 : " + reponse);
  return false;
}

// Envoyer une commande AT
bool commandeAT(String commande, String reponse,
                unsigned long timeout) {
  esp.println(commande);
  return attendre(reponse, timeout);
}

// Connexion au Wi-Fi
bool connecterWiFi() {
  commandeAT("AT+CWMODE=1", "OK", 3000);

  String wifi = "AT+CWJAP=\"";
  wifi += SSID;
  wifi += "\",\"";
  wifi += PASSWORD;
  wifi += "\"";

  Serial.println("Connexion au Wi-Fi...");

  if (commandeAT(wifi, "OK", 20000)) {
    Serial.println("Wi-Fi connecte !");
    return true;
  }

  Serial.println("Echec connexion Wi-Fi");
  return false;
}

// Lecture et conversion du NTC
float lireTemperature() {
  int adc = analogRead(PIN_NTC);

  if (adc <= 0 || adc >= 1023) {
    return NAN;
  }

  // Montage : 5V - R_FIXE - A0 - NTC - GND
  float resistance = R_FIXE * adc / (1023.0 - adc);

  float temperatureK = 1.0 /
    ((1.0 / T_NOMINALE) +
     (log(resistance / R_NTC) / BETA));

  return temperatureK - 273.15;
}

// Lecture et conversion du HR202
float lireHumidite() {
  int adc = analogRead(PIN_HR202);

  float humidite =
    (float)(adc - HR202_RAW_AT_0) * 100.0 /
    (HR202_RAW_AT_100 - HR202_RAW_AT_0);

  return constrain(humidite, 0.0, 100.0);
}

// Envoi des donnees au Cloud
bool envoyerCloud(float temperature, float humidite) {

  // Ouvrir une connexion TCP
  if (!commandeAT(
    "AT+CIPSTART=\"TCP\",\"api.thingspeak.com\",80",
    "OK", 8000)) {
    Serial.println("Erreur ouverture TCP");
    return false;
  }

  String requete = "GET /update?api_key=";
  requete += API_KEY;
  requete += "&field1=";
  requete += String(temperature, 2);
  requete += "&field2=";
  requete += String(humidite, 1);
  requete += " HTTP/1.1\r\n";
  requete += "Host: api.thingspeak.com\r\n";
  requete += "Connection: close\r\n\r\n";

  String commande = "AT+CIPSEND=";
  commande += String(requete.length());

  if (!commandeAT(commande, ">", 5000)) {
    Serial.println("Erreur CIPSEND");
    commandeAT("AT+CIPCLOSE", "OK", 2000);
    return false;
  }

  esp.print(requete);

  bool resultat = attendre("SEND OK", 10000);

  // Laisser le temps au serveur de traiter
  attendre("CLOSED", 5000);

  if (resultat) {
    Serial.println("Donnees envoyees au Cloud !");
  } else {
    Serial.println("Echec transmission Cloud");
  }

  return resultat;
}

void setup() {
  Serial.begin(9600);
  esp.begin(9600);

  Serial.println("Demarrage du noeud IoT agricole");

  delay(2000);

  commandeAT("AT+RST", "ready", 10000);
  commandeAT("ATE0", "OK", 3000);
  commandeAT("AT+CIPMUX=0", "OK", 3000);

  connecterWiFi();
}

void loop() {

  if (millis() - dernierEnvoi >= INTERVALLE) {

    dernierEnvoi = millis();

    float temperature = lireTemperature();
    float humidite = lireHumidite();

    Serial.println("-------------------------");
    Serial.print("Temperature : ");
    Serial.print(temperature);
    Serial.println(" °C");

    Serial.print("Humidite : ");
    Serial.print(humidite);
    Serial.println(" %");

    if (isnan(temperature)) {
      Serial.println("Erreur lecture NTC");
      return;
    }

    if (envoyerCloud(temperature, humidite)) {
      Serial.println("Transmission terminee.");
    } else {
      Serial.println("Tentative de reconnexion Wi-Fi...");
      connecterWiFi();
    }
  }
}
