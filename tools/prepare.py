"""Create a self-contained Arduino sketch under build/. No network in demo mode."""
import argparse
import getpass
import hashlib
import ipaddress
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import urllib.request

from PIL import ImageFont
from indexer import generate

ROOT = Path(__file__).resolve().parents[1]
NETWORKS = tuple(map(ipaddress.ip_network, ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")))


def demo():
    artists = [{"id": str(i + 1), "name": name}
               for i, name in enumerate(("Isla Cero", "Forma Lunar", "Órbita Sur", "Taller Nube"))]
    albums, tracks = [], []
    for i, title in enumerate(("Aire de vidrio", "Bajo la bruma", "Cinta solar", "Delta azul",
                               "Ecos de sal", "Faro de papel", "Gravedad leve", "Horizonte 08")):
        artist = artists[i % len(artists)]
        album = dict(id=str(i+1), name=title, by=artist["name"], artists=[artist["id"]])
        albums.append(album)
        for n in range(1, 9):
            tracks.append(dict(name=f"{title} · {n:02}", by=artist["name"], album=album["id"],
                               artists=album["artists"], duration=180, disc=1, number=n,
                               paths=[f"demo/{i}/{n}.flac"]))
    return dict(artists=artists, albums=albums, tracks=tracks, playlists=[],
                samples=[("Primeras luces", list(range(0, 64, 8)), 0)])


def local_ip(text):
    addr = ipaddress.IPv4Address(text)
    if not any(addr in block for block in NETWORKS):
        raise ValueError("Usa una IPv4 de tu red privada")
    return str(addr)


def identifier(value):
    if not isinstance(value, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,100}", value):
        raise ValueError("Identificador no válido")
    return value


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


def read_catalog(api):
    sources = [p for p in api("providers") if p["domain"] == "filesystem_local"
               and p.get("available", True)]
    if len(sources) != 1:
        raise ValueError("Se necesita una única fuente activa de archivos locales")
    source = identifier(sources[0]["instance_id"])
    result = {}
    for kind in ("tracks", "albums", "artists", "playlists"):
        count = api(f"music/{kind}/count")
        entries = {}
        for offset in range(0, count, 500):
            page = api(f"music/{kind}/library_items", limit=500, offset=offset)
            for item in page:
                key = str(int(item["item_id"]))
                row = dict(id=key, name=item["name"])
                if kind in ("tracks", "albums"):
                    artists = item.get("artists") or []
                    row.update(artists=[str(a["item_id"]) for a in artists],
                               by=", ".join(a["name"] for a in artists))
                if kind == "tracks":
                    paths = [m["item_id"] for m in item["provider_mappings"]
                             if m.get("provider_domain") == "filesystem_local"
                             and m.get("provider_instance", source) == source and m.get("available", True)]
                    if not paths:
                        raise ValueError("La biblioteca debe contener solo pistas locales disponibles")
                    row.update(paths=paths, album=str((item.get("album") or {}).get("item_id", "")),
                               duration=int(item.get("duration") or 0), disc=int(item.get("disc_number") or 0),
                               number=int(item.get("track_number") or 0))
                entries[key] = row
        if len(entries) != count:
            raise ValueError("El índice cambió durante la lectura. Repite tras la sincronización")
        result[kind] = list(entries.values())
    return result, source


def fetch(host, want_move):
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}), NoRedirect())

    def request(route, body=None, token=None):
        headers = {"Content-Type": "application/json"}
        if token:
            headers["Authorization"] = "Bearer " + token
        payload = json.dumps(body).encode() if body is not None else None
        req = urllib.request.Request(f"http://{host}:8095{route}", payload, headers)
        with opener.open(req, timeout=45) as response:
            raw = response.read()
            return json.loads(raw) if raw.strip() else None

    server = identifier(request("/info")["server_id"])
    print("Music Assistant por HTTP local. Continúa solo en tu red de confianza.")
    user = input("Usuario local de Music Assistant: ")
    password = getpass.getpass("Contraseña: ")
    token = request("/auth/login", dict(provider_id="builtin", device_name="ANDROSS index",
                                        credentials=dict(username=user, password=password)))["token"]
    del password

    def api(command, **args):
        return request("/api", dict(command=command, args=args), token)

    try:
        data, source = read_catalog(api)
        move = ""
        if want_move:
            options = [p for p in api("players/all", return_unavailable=False)
                       if p.get("provider") == "sonos" and p.get("available", True)]
            if not options:
                raise ValueError("Conecta tu Sonos Move o prepara el índice sin --move")
            for i, p in enumerate(options, 1):
                print(i, p.get("name") or p.get("display_name"))
            choice = int(input("Número de tu Sonos Move: "))
            if not 1 <= choice <= len(options):
                raise ValueError("Selección no válida")
            move = identifier(options[choice-1]["player_id"])
        return data, server, source, move
    finally:
        api("auth/logout")


def get_font(font):
    for path in ([font] if font else ["DejaVuSans-Bold.ttf", "arialbd.ttf", "/System/Library/Fonts/Supplemental/Arial Bold.ttf"]):
        try:
            return str(ImageFont.truetype(path, 20).path)
        except OSError:
            pass
    raise SystemExit("Indica una fuente TrueType latina con --font")


def prepare():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", type=local_ip, help="IPv4 de Music Assistant. Sin ella se prepara la demo.")
    parser.add_argument("--move", action="store_true", help="Elegir una Sonos Move para reconexión y EQ")
    parser.add_argument("--font", help="Ruta local de una fuente TTF")
    args = parser.parse_args()
    if args.move and not args.server:
        parser.error("--move requiere --server")
    font = get_font(args.font)
    if args.server:
        data, server, source, move = fetch(args.server, args.move)
        storage = "a8" + hashlib.sha256(server.encode()).hexdigest()[:12]
        mode = "local"
    else:
        data, server, source, move, storage, mode = demo(), "", "", "", "andross-demo", "demo"
    out = ROOT / "build" / mode / "Andross"
    out.mkdir(parents=True, exist_ok=True)
    for file in ("Andross.ino", "catalog.h", "main.cpp", "portadas.h", "servidor.h", "sonido.h", "visual.h"):
        shutil.copyfile(ROOT / "firmware" / "Andross" / file, out / file)
    config = dict(serverId=server, host=args.server or "", source=source, moveId=move, storage=storage)
    lines = [f'constexpr char {key}[]="{value}";' for key, value in config.items()]
    (out / "local.h").write_text("#pragma once\nnamespace localConfig {\n" + "\n".join(lines) + "\n}\n", encoding="ascii")
    generate(data, out)
    subprocess.run([sys.executable, str(ROOT / "tools" / "font.py"), str(out), font], check=True)
    print(f"Sketch listo en build/{mode}/Andross")


if __name__ == "__main__":
    prepare()
