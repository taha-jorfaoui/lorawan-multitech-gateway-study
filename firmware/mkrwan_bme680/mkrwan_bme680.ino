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
  modem.setADR(false);   // pas d'ADR pendant les essais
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

  // DR5 = SF7 : reapplique avant chaque envoi (le modem repasse en DR0/SF12 sinon)
  bool okDr = modem.dataRate(5);
  Serial.print("DR demande 5, ok = "); Serial.print(okDr);
  Serial.print(", DR actuel = "); Serial.println(modem.getDataRate());

  modem.beginPacket();
  modem.write(buf, sizeof(buf));
  int err = modem.endPacket(false);   // non confirme
  Serial.println(err > 0 ? "Envoi OK" : "Envoi echoue");

  delay(INTERVAL_MS);
}
