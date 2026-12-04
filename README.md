# Chaîne LoRaWAN de bout en bout : capteurs, passerelle MultiTech, ChirpStack et Grafana

> *Master 2 project: end-to-end LoRaWAN (EU868) measurement chain. Two Arduino MKR WAN 1310 sensors (one real with a BME680, one simulated) send temperature, humidity and pressure through a MultiTech Conduit gateway to a ChirpStack server running in Docker; data goes through MQTT, Telegraf and InfluxDB to a live Grafana dashboard.*

## Contexte

Projet du Master 2 EEA « Capteurs, Électronique et Objets Connectés » (Université de Montpellier), 2026.
Objectif : mettre en service un réseau LoRaWAN privé longue portée et basse consommation, puis visualiser en direct les mesures de capteurs de température, d'humidité et de pression, en suivant la qualité de la liaison radio (RSSI, SNR).

## Architecture

![Architecture de la chaîne](docs/img/architecture.jpg)

```mermaid
flowchart LR
  S1["Capteur réel<br/>MKR WAN 1310 + BME680"] -- "LoRa EU868" --> GW["Passerelle MultiTech Conduit<br/>MTCDT-247A"]
  S2["Capteur simulé<br/>MKR WAN 1310"] -- "LoRa EU868" --> GW
  GW -- "UDP 1700<br/>Ethernet ou Wi-Fi" --> CS["ChirpStack v4<br/>+ Gateway Bridge"]
  CS --> MQ["Mosquitto (MQTT)"]
  MQ --> TG["Telegraf"]
  TG --> DB[("InfluxDB 2.7")]
  DB --> GR["Grafana 11.3<br/>tableau de bord"]
  MQ --> PY["tools/graphique_live.py"]
```

Les capteurs parlent en LoRa à la passerelle, qui envoie des paquets UDP au PC. Sur le PC, les services Docker se passent les mesures jusqu'à l'affichage dans Grafana.

## Matériel et logiciels

| Élément | Rôle | Détail |
|---|---|---|
| Arduino MKR WAN 1310 + BME680 | Capteur réel | Température, humidité, pression ; LoRaWAN en OTAA, classe A |
| Seconde MKR WAN 1310 | Capteur simulé | Valeurs fictives (sinusoïdes et bruit), sans capteur branché |
| MultiTech Conduit MTCDT-247A | Passerelle | mPower 6.3.6, packet forwarder Semtech UDP (port 1700), Ethernet puis Wi-Fi comme WAN |
| PC Windows + Docker | Serveur | ChirpStack v4.20, Gateway Bridge, Mosquitto (MQTT, port 1883) |
| InfluxDB 2.7 + Telegraf 1.32 | Stockage | Telegraf lit les messages MQTT et les écrit dans InfluxDB |
| Grafana 11.3 | Visualisation | Tableau de bord provisionné par fichiers, rafraîchi toutes les 5 s |
| `tools/graphique_live.py` | Contrôle | Graphique matplotlib en direct à partir du flux MQTT |

| Capteur réel (MKR WAN 1310 + BME680) | Banc de test : capteur réel et capteur simulé | Passerelle MultiTech Conduit |
|---|---|---|
| ![](docs/img/capteur_bme680.jpg) | ![](docs/img/banc_capteur_reel_et_simule.jpg) | ![](docs/img/passerelle_multitech_conduit.jpg) |

## Format de la trame

Les capteurs envoient 6 octets (grand-boutiste) :

| Octets | Contenu | Type |
|---|---|---|
| 0–1 | température × 100 | entier signé 16 bits |
| 2–3 | humidité × 100 | non signé 16 bits |
| 4–5 | pression en hPa × 10 | non signé 16 bits |

Le décodeur JavaScript du profil d'appareil ChirpStack ([`firmware/mkrwan_bme680/decodeur_chirpstack.js`](firmware/mkrwan_bme680/decodeur_chirpstack.js)) renvoie `temperature_c`, `humidite_pct` et `pression_hpa`.

## Mise en route

1. **Serveur** : copier `docker/grafana/grafana.env.example` en `docker/grafana/grafana.env` (valeurs au choix), remplacer le `secret` de `docker/configuration/chirpstack/chirpstack.toml`, puis, depuis `docker/` :
   ```
   docker compose --env-file grafana/grafana.env -f docker-compose.yml -f docker-compose.grafana.yml up -d
   ```
   Interface ChirpStack : <http://localhost:8080> ; Grafana : <http://localhost:3000>.
2. **Passerelle** : dans le menu LoRaWAN de la passerelle, choisir le packet forwarder Semtech UDP avec l'adresse du PC et le port 1700 (montant et descendant), puis la déclarer dans ChirpStack avec son Gateway EUI. Si le PC change d'adresse IP, la mettre à jour dans la passerelle.
3. **ChirpStack** : créer dans l'ordre la passerelle, le profil d'appareil (décodeur de payload et trois mesures de type Gauge), l'application, puis chaque capteur avec son DevEUI et sa clé d'application.
4. **Capteurs** : renseigner la clé OTAA dans les sketches de `firmware/` (elle est volontairement vide dans ce dépôt), téléverser, ouvrir le moniteur série. Enregistrer l'appareil dans ChirpStack avant le join ; en cas d'échec, appuyer sur reset.
5. **Contrôle** : `pip install -r tools/requirements.txt` puis `python tools/graphique_live.py` (option `--demo` pour un essai sans capteur).

## Résultats

La chaîne fonctionne de bout en bout : les deux capteurs transmettent en continu, la passerelle reste en ligne en Ethernet comme en Wi-Fi, et Grafana affiche une valeur par minute (moyenne) ainsi que chaque trame reçue.
Sur un relevé : capteur réel à 21,9 °C, 49,4 %H et 1026,8 hPa avec un RSSI de −25 dBm ; capteur simulé à 21,4 °C, 56,3 %H et 1013,5 hPa avec un RSSI de −53 dBm.

![Tableau de bord Grafana](docs/img/grafana_tableau_de_bord.jpg)
![Pression et qualité de la liaison radio](docs/img/grafana_qualite_radio.jpg)
![Tableau de bord en direct près de la passerelle](docs/img/tableau_de_bord_en_direct.jpg)

## Difficultés rencontrées et ce que j'ai appris

### Deux difficultés

1. **Les envois échouaient alors que tout semblait correct.** Le capteur affichait « Envoi échoué » sans autre indice. La cause était le duty cycle de 1 % : à SF12, une trame occupe environ 1,2 s d'antenne, ce qui impose environ 2 min d'attente avant la suivante, et le modem refuse tout envoi pendant ce délai. J'ai fini par la trouver en vérifiant le code de retour de `endPacket` dans le programme, puis j'ai désactivé le duty cycle pour les tests.
2. **Le capteur simulé n'arrivait pas à rejoindre le réseau.** Le join OTAA était refusé : le modem impose environ 2 min entre deux essais, et chaque essai raté repoussait le suivant. En enregistrant d'abord l'appareil dans ChirpStack (DevEUI et clé d'application), puis en appuyant sur reset, le join passe dès le premier essai.

### Trois apprentissages

1. **La réglementation radio fixe le rythme de la chaîne, pas seulement le matériel.** Le duty cycle de 1 % à SF12 limite les envois à environ une trame toutes les 2 minutes. Je dimensionne maintenant la cadence d'envoi (30 minutes en mise en service) en partant de la durée d'émission et du duty cycle.
2. **En OTAA, l'ordre de mise en service compte.** L'appareil doit exister dans le serveur réseau avant la demande de join, sinon chaque échec bloque l'essai suivant : l'ordre est documenté dans la section « Mise en route ».
3. **Une chaîne de bout en bout se débogue étage par étage.** Moniteur série pour le capteur, déclaration de la passerelle dans ChirpStack, flux MQTT, puis Telegraf, InfluxDB et Grafana : un contrôle à chaque étage (le script `tools/graphique_live.py` lit directement le flux MQTT) permet de savoir où la donnée s'arrête au lieu de chercher dans toute la chaîne.

### Autres problèmes et solutions

| Problème | Cause | Solution |
|---|---|---|
| « Envoi échoué » sur le capteur | Modem bloqué par le duty cycle de 1 % (SF12, environ 1,2 s d'émission, soit environ 2 min d'attente) | Duty cycle désactivé pour les tests, code de retour de `endPacket` vérifié dans le programme |
| Join refusé sur le capteur simulé | Limite de join du modem (environ 2 min entre deux essais) | Enregistrer l'appareil dans ChirpStack d'abord, puis appuyer sur reset |
| Graphiques ChirpStack trop larges | Granularité minimale d'une heure | Script Python en direct, puis Grafana avec moyenne par minute |
| Passerelle injoignable en Wi-Fi | Accès HTTPS via le WAN désactivé par défaut | Activé dans *Access Configuration* (certificat auto-signé à accepter) |
| Variables absentes dans Docker Compose | `env_file` ne sert pas à l'interpolation | Lancer avec `--env-file` |

## Limites et suite

- Les trames montantes restent en DR0 (SF12) malgré `dataRate(5)` : cause à élucider.
- Le BME680 a une précision d'environ ±1 °C, insuffisante pour une exigence de 0,1 °C : prévoir un TMP117 ou une sonde Pt100.
- Le serveur tourne sur un PC local : la version finale doit utiliser un serveur ChirpStack en ligne.
- Mise en service : envoi toutes les 30 minutes, duty cycle réactivé, clés secrètes régénérées.

## Contenu du dépôt

```
docker/      ChirpStack, Mosquitto, Telegraf, InfluxDB, Grafana (Docker Compose, dashboard provisionné)
firmware/    sketches Arduino MKR WAN 1310 (capteur réel, variante, capteur simulé) et décodeur ChirpStack
tools/       graphique_live.py : graphique en direct à partir du flux MQTT
docs/img/    schéma et photos du montage, captures Grafana
```

## Sécurité

Les clés OTAA, le secret ChirpStack et les identifiants Grafana/InfluxDB ne sont pas publiés : les fichiers du dépôt contiennent des valeurs à remplacer, et `grafana.env` est ignoré par git.
La configuration ChirpStack est dérivée de [chirpstack-docker](https://github.com/chirpstack/chirpstack-docker) (licence MIT).
