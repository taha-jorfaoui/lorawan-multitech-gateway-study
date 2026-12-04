"""
Graphique en direct des mesures du capteur (ChirpStack -> MQTT -> courbes).

Une courbe par mesure, un point a chaque trame recue (toutes les 10 s avec le sketch actuel),
axe du temps gradue a la minute, axe vertical zoome automatiquement sur les valeurs.
Chaque trame est aussi enregistree dans mesures.csv (a cote du script).

Installation (une seule fois) :   pip install paho-mqtt matplotlib
Lancement :                       python graphique_live.py
Essai sans capteur :              python graphique_live.py --demo
"""
import argparse
import csv
import json
import os
import random
import threading
import time
from collections import deque
from datetime import datetime, timedelta

import matplotlib.dates as mdates
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation

# ---- Reglages a adapter si besoin -------------------------------------------------------
MQTT_HOST = "localhost"
MQTT_PORT = 1883
APPLICATION_ID = "00000000-0000-0000-0000-000000000000"   # identifiant de l application ChirpStack
DEVICE_EUI = "0000000000000000"   # DevEUI du capteur (ChirpStack > Devices)
# -----------------------------------------------------------------------------------------

MESURES = [
    ("temperature_c", "Température (°C)", "tab:red", 0.3),     # (cle, titre, couleur, marge mini en y)
    ("humidite_pct", "Humidité (%)", "tab:blue", 1.0),
    ("pression_hpa", "Pression (hPa)", "tab:green", 0.5),
]

lock = threading.Lock()
temps = deque(maxlen=20000)
valeurs = {cle: deque(maxlen=20000) for cle, *_ in MESURES}
dernier_fcnt = None
CSV_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "mesures.csv")


def enregistrer(t, obj):
    """Ajoute une mesure aux courbes et au fichier CSV."""
    with lock:
        temps.append(t)
        for cle, *_ in MESURES:
            valeurs[cle].append(obj.get(cle))
    nouveau = not os.path.exists(CSV_PATH)
    with open(CSV_PATH, "a", newline="", encoding="utf-8") as f:
        w = csv.writer(f, delimiter=";")
        if nouveau:
            w.writerow(["heure"] + [c for c, *_ in MESURES])
        w.writerow([t.strftime("%Y-%m-%d %H:%M:%S")] + [obj.get(c) for c, *_ in MESURES])


def demarrer_mqtt():
    import paho.mqtt.client as mqtt

    topic = f"application/{APPLICATION_ID}/device/{DEVICE_EUI}/event/up"

    def on_connect(client, userdata, *args):
        print(f"Connecté à MQTT {MQTT_HOST}:{MQTT_PORT}, écoute de {topic}")
        client.subscribe(topic)

    def on_message(client, userdata, msg):
        global dernier_fcnt
        try:
            d = json.loads(msg.payload)
        except ValueError:
            return
        obj = d.get("object") or {}
        if not obj:
            return
        fcnt = d.get("fCnt")
        if fcnt is not None and fcnt == dernier_fcnt:
            return
        dernier_fcnt = fcnt
        enregistrer(datetime.now(), obj)
        print(datetime.now().strftime("%H:%M:%S"), obj)

    try:  # paho-mqtt 2.x
        client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
    except AttributeError:  # paho-mqtt 1.x
        client = mqtt.Client()
    client.on_connect = on_connect
    client.on_message = on_message
    client.connect(MQTT_HOST, MQTT_PORT, 60)
    client.loop_start()


def demarrer_demo():
    """Fausses mesures toutes les 10 s pour tester l'affichage."""
    def boucle():
        t0 = random.uniform(22, 23)
        while True:
            enregistrer(datetime.now(), {
                "temperature_c": round(t0 + random.uniform(-0.15, 0.15), 2),
                "humidite_pct": round(47.6 + random.uniform(-0.4, 0.4), 2),
                "pression_hpa": round(1027.1 + random.uniform(-0.2, 0.2), 1),
            })
            time.sleep(10)
    threading.Thread(target=boucle, daemon=True).start()


def construire_figure(fenetre_min):
    fig, axes = plt.subplots(len(MESURES), 1, sharex=True, figsize=(11, 8))
    fig.suptitle("Capteur MKR-WAN-BME680-2 : mesures en direct", fontsize=13)
    lignes = []
    for ax, (cle, titre, couleur, _) in zip(axes, MESURES):
        (ligne,) = ax.plot([], [], marker="o", markersize=4, color=couleur, linewidth=1.4)
        ax.set_ylabel(titre)
        ax.grid(True, which="major", alpha=0.5)
        ax.grid(True, which="minor", alpha=0.2)
        lignes.append(ligne)
    ax = axes[-1]
    fin0 = datetime.now()
    ax.set_xlim(fin0 - timedelta(minutes=fenetre_min), fin0 + timedelta(seconds=15))
    ax.xaxis.set_major_locator(mdates.MinuteLocator(interval=1))
    ax.xaxis.set_major_formatter(mdates.DateFormatter("%H:%M"))
    ax.xaxis.set_minor_locator(mdates.SecondLocator(bysecond=range(0, 60, 10)))
    ax.set_xlabel("Heure (un trait par minute, un trait fin toutes les 10 s)")
    fig.autofmt_xdate(rotation=45)
    fig.tight_layout(rect=(0, 0, 1, 0.96))

    def maj(_):
        with lock:
            x = list(temps)
            ys = {c: list(valeurs[c]) for c, *_ in MESURES}
        fin = datetime.now()
        debut = fin - timedelta(minutes=fenetre_min)
        for ligne, ax_i, (cle, _t, _c, marge) in zip(lignes, axes, MESURES):
            pts = [(a, b) for a, b in zip(x, ys[cle]) if b is not None and a >= debut]
            if pts:
                ligne.set_data([p[0] for p in pts], [p[1] for p in pts])
                lo, hi = min(p[1] for p in pts), max(p[1] for p in pts)
                milieu, demi = (lo + hi) / 2, max((hi - lo) / 2 * 1.3, marge)
                ax_i.set_ylim(milieu - demi, milieu + demi)
        axes[-1].set_xlim(debut, fin + timedelta(seconds=15))
        return lignes

    return fig, maj


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--fenetre", type=int, default=10, help="minutes affichées (défaut 10)")
    ap.add_argument("--demo", action="store_true", help="fausses mesures pour tester")
    args = ap.parse_args()

    if args.demo:
        demarrer_demo()
    else:
        demarrer_mqtt()
    fig, maj = construire_figure(args.fenetre)
    anim = FuncAnimation(fig, maj, interval=1000, cache_frame_data=False)
    plt.show()
