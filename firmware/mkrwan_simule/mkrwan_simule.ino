// Noeud LoRaWAN SIMULE : Arduino MKR WAN 1310 SANS capteur.
// Envoie des mesures FICTIVES (meme format 6 octets que le vrai capteur) :
// temperature x100 (int16), humidite x100 (uint16), pression hPa x10 (uint16), big-endian.
// Les valeurs varient lentement + un peu de bruit, pour tester la chaine capteur -> ChirpStack -> Grafana.
#include <MKRWAN.h>

LoRaModem modem;

// Cles OTAA : a recopier dans ChirpStack (onglet OTAA keys du capteur)
const char appEui[] = "0000000000000000";
const char appKey[] = "00000000000000000000000000000000";   // A REMPLACER : cle OTAA du capteur (ChirpStack > OTAA keys). Ne jamais la publier.

// 20 s : evite de se marcher dessus avec le vrai capteur (10 s) sur le meme canal radio
const unsigned long INTERVAL_MS = 20000UL;

// Valeurs centrales des mesures fictives
const float T0 = 21.5f;     // degres C
const float H0 = 55.0f;     // % d'humidite
const float P0 = 1013.0f;   // hPa

float bruit(float amplitude) {
  return (random(-1000, 1001) / 1000.0f) * amplitude;
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 5000) {}
  randomSeed(analogRead(A0) ^ micros());

  Serial.println("=== CAPTEUR SIMULE (aucune mesure reelle) ===");
  if (!modem.begin(EU868)) {
    Serial.println("Modem LoRa : echec de demarrage");
    while (true) {}
  }
  Serial.print("Version modem : ");
  Serial.println(modem.version());
  Serial.print("DevEUI : ");
  Serial.println(modem.deviceEUI());   // a recopier dans ChirpStack

  modem.configureClass(CLASS_A);
  while (!modem.joinOTAA(appEui, appKey)) {
    Serial.println("Join refuse ou pas de reponse (capteur pas encore declare dans ChirpStack ?), nouvel essai dans 30 s");
    delay(30000);
  }
  Serial.println("Join OK");
  modem.setADR(false);
  modem.dutyCycle(false);   // essais de laboratoire uniquement (voir le sketch du capteur 2)
  modem.dataRate(5);
}

void loop() {
  float s = millis() / 1000.0f;
  // variation lente (periode 10 min) + variation plus rapide (97 s) + bruit
  float temperature = T0 + 1.2f * sin(2 * PI * s / 600.0f) + 0.4f * sin(2 * PI * s / 97.0f) + bruit(0.08f);
  float humidite    = H0 - 4.0f * sin(2 * PI * s / 600.0f) + bruit(0.3f);
  float pression    = P0 + 0.6f * sin(2 * PI * s / 1800.0f) + bruit(0.05f);

  int16_t  t = (int16_t)lround(temperature * 100.0f);
  uint16_t h = (uint16_t)lround(humidite * 100.0f);
  uint16_t p = (uint16_t)lround(pression * 10.0f);

  uint8_t buf[6] = { (uint8_t)(t >> 8), (uint8_t)t, (uint8_t)(h >> 8), (uint8_t)h,
                     (uint8_t)(p >> 8), (uint8_t)p };

  Serial.print("[SIMULE] T = "); Serial.print(t / 100.0); Serial.print(" C  RH = "); Serial.print(h / 100.0);
  Serial.print(" %  P = "); Serial.print(p / 10.0); Serial.println(" hPa");

  modem.dataRate(5);
  Serial.print("DR = "); Serial.println(modem.getDataRate());

  modem.beginPacket();
  modem.write(buf, sizeof(buf));
  int err = modem.endPacket(false);   // non confirme
  Serial.print("endPacket = "); Serial.print(err);
  Serial.println(err > 0 ? "  -> Envoi OK" : "  -> Envoi echoue (rien n'est parti)");

  delay(INTERVAL_MS);
}
