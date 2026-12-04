// Noeud LoRaWAN : Arduino MKR WAN 1310 + BME680 (Pimoroni, I2C)
// Envoie 6 octets : temperature x100 (int16), humidite x100 (uint16), pression hPa x10 (uint16), big-endian
#include <MKRWAN.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include "Adafruit_BME680.h"

LoRaModem modem;
Adafruit_BME680 bme;

// Cles OTAA : a recopier dans ChirpStack (onglet OTAA keys du capteur)
const char appEui[] = "0000000000000000";
const char appKey[] = "00000000000000000000000000000000";   // A REMPLACER : cle OTAA du capteur (ChirpStack > OTAA keys). Ne jamais la publier.

// 10 s pour les essais (SF7 obligatoire, voir plus bas) ; usage reel : 1800000UL (30 min)
const unsigned long INTERVAL_MS = 10000UL;

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 5000) {}

  if (!bme.begin(0x76) && !bme.begin(0x77)) {
    Serial.println("BME680 introuvable : verifier SDA (pin 11), SCL (pin 12), 3.3V, GND");
    while (true) {}
  }
  bme.setTemperatureOversampling(BME680_OS_8X);
  bme.setHumidityOversampling(BME680_OS_2X);
  bme.setPressureOversampling(BME680_OS_4X);
  bme.setIIRFilterSize(BME680_FILTER_SIZE_3);
  bme.setGasHeater(0, 0);  // resistance de chauffe du gaz coupee : pas d'auto-echauffement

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
    Serial.println("Join refuse ou pas de reponse, nouvel essai dans 30 s");
    delay(30000);
  }
  Serial.println("Join OK");
  modem.setADR(false);        // pas d'ADR pendant les essais
  // Essais de laboratoire uniquement : le modem bloque l'emission apres chaque trame SF12
  // (limite 1 %). A SF7 + 10 s on reste a ~0,5 % : la limite legale est respectee quand meme.
  // Pour le projet reel (1 mesure / 30 min), remettre dutyCycle(true) ou supprimer cette ligne.
  modem.dutyCycle(false);
  modem.dataRate(5);          // DR5 = SF7 / 125 kHz
  Serial.print("DR apres join = "); Serial.println(modem.getDataRate());
}

void loop() {
  if (!bme.performReading()) {
    Serial.println("Lecture BME680 impossible");
    delay(5000);
    return;
  }
  int16_t  t = (int16_t)lround(bme.temperature * 100.0);
  uint16_t h = (uint16_t)lround(bme.humidity * 100.0);
  uint16_t p = (uint16_t)lround(bme.pressure / 10.0);   // Pa -> hPa x10

  uint8_t buf[6] = { (uint8_t)(t >> 8), (uint8_t)t, (uint8_t)(h >> 8), (uint8_t)h,
                     (uint8_t)(p >> 8), (uint8_t)p };

  Serial.print("T = "); Serial.print(t / 100.0); Serial.print(" C  RH = "); Serial.print(h / 100.0);
  Serial.print(" %  P = "); Serial.print(p / 10.0); Serial.println(" hPa");

  // DR5 = SF7 : on verifie avant chaque envoi, on ne transmet jamais en SF12 (trop long)
  modem.dataRate(5);
  int dr = modem.getDataRate();
  Serial.print("DR = "); Serial.println(dr);
  if (dr != 5) {
    Serial.println("DR != 5 : envoi annule, nouvel essai au prochain cycle");
    delay(INTERVAL_MS);
    return;
  }

  modem.beginPacket();
  modem.write(buf, sizeof(buf));
  int err = modem.endPacket(false);   // non confirme
  // Le code retour reel est affiche pour savoir ce que le modem repond
  Serial.print("endPacket = "); Serial.print(err);
  Serial.println(err > 0 ? "  -> Envoi OK" : "  -> Envoi echoue (rien n'est parti)");

  delay(INTERVAL_MS);
}