#!/usr/bin/env python3
"""Tests 100 % CPU (zéro GPU) du pont Web UniversPC, du client PWA et du lanceur PowerShell."""

from __future__ import annotations

import asyncio
import base64
import hashlib
import json
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

BRIDGE_DIR = pathlib.Path(__file__).resolve().parent
REPO_ROOT = BRIDGE_DIR.parents[1]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from pipeline.fusion import carte  # noqa: E402
from pipeline.web_bridge import serveur_univers as srv  # noqa: E402

CLIENT_HTML = BRIDGE_DIR / 'client.html'
LAUNCHER_PS1 = BRIDGE_DIR / 'lancer_tunnel_univers.ps1'
SERVEUR_PY = BRIDGE_DIR / 'serveur_univers.py'

# Faux moteur TCP loopback minimaliste (100 % CPU, parle exactement le protocole binaire --flux-web)
MOCK_ENGINE_CODE = r"""
import json, socket, struct, sys, threading, time

port = int(sys.argv[1])
log_path = sys.argv[2]

JPEG_MIN = b'\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00\xff\xd9'
STATE_JSON = json.dumps({
    'target': 'Terre',
    'dist': '12 742 km',
    'date': '2026-12-02',
    'fps': 60,
    'cinema': False,
    'belts': True,
    'paused': False,
}, ensure_ascii=False).encode('utf-8')

srv_sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
srv_sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv_sock.bind(('127.0.0.1', port))
srv_sock.listen(1)
srv_sock.settimeout(10.0)

conn, _ = srv_sock.accept()
conn.settimeout(0.2)
stop = threading.Event()

def sender():
    # Envoie immédiatement un état JSON + une image JPEG puis entretient le flux
    try:
        conn.sendall(struct.pack('<IB', len(STATE_JSON), 2) + STATE_JSON)
        for _ in range(40):
            if stop.is_set():
                break
            conn.sendall(struct.pack('<IB', len(JPEG_MIN), 1) + JPEG_MIN)
            time.sleep(0.05)
    except OSError:
        pass

t = threading.Thread(target=sender, daemon=True)
t.start()

buf = b''
with open(log_path, 'a', encoding='utf-8') as logf:
    deadline = time.monotonic() + 15.0
    while not stop.is_set() and time.monotonic() < deadline:
        try:
            chunk = conn.recv(4096)
            if not chunk:
                break
            buf += chunk
            while b'\n' in buf:
                line, buf = buf.split(b'\n', 1)
                txt = line.decode('utf-8', errors='replace').strip()
                if not txt:
                    continue
                logf.write(txt + '\n')
                logf.flush()
                try:
                    msg = json.loads(txt)
                    if msg.get('t') == 'quit':
                        stop.set()
                        break
                except Exception:
                    pass
        except socket.timeout:
            continue
        except OSError:
            break

stop.set()
try:
    conn.close()
finally:
    srv_sock.close()
"""


async def _http_get(port: int, path: str) -> tuple[int, dict[str, str], bytes]:
    reader, writer = await asyncio.open_connection('127.0.0.1', port)
    req = f'GET {path} HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nConnection: close\r\n\r\n'.encode('ascii')
    writer.write(req)
    await writer.drain()
    raw = await reader.read()
    writer.close()
    await writer.wait_closed()
    head, _, body = raw.partition(b'\r\n\r\n')
    lines = head.decode('latin-1').split('\r\n')
    status = int(lines[0].split(' ')[1])
    headers = {}
    for line in lines[1:]:
        if ':' in line:
            k, v = line.split(':', 1)
            headers[k.strip().lower()] = v.strip()
    return status, headers, body


def _encode_client_ws_frame(opcode: int, payload: bytes, mask: bytes = b'\x12\x34\x56\x78') -> bytes:
    n = len(payload)
    hdr = bytearray([0x80 | (opcode & 0x0F)])
    if n < 126:
        hdr.append(0x80 | n)
    elif n < 65_536:
        hdr.append(0x80 | 126)
        hdr.extend(struct.pack('!H', n))
    else:
        hdr.append(0x80 | 127)
        hdr.extend(struct.pack('!Q', n))
    hdr.extend(mask)
    masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
    return bytes(hdr) + masked


async def _read_server_ws_frame(reader: asyncio.StreamReader, timeout: float = 5.0) -> tuple[int, bytes]:
    hdr = await asyncio.wait_for(reader.readexactly(2), timeout=timeout)
    opcode = hdr[0] & 0x0F
    length = hdr[1] & 0x7F
    if length == 126:
        (length,) = struct.unpack('!H', await asyncio.wait_for(reader.readexactly(2), timeout=timeout))
    elif length == 127:
        (length,) = struct.unpack('!Q', await asyncio.wait_for(reader.readexactly(8), timeout=timeout))
    payload = await asyncio.wait_for(reader.readexactly(length), timeout=timeout) if length else b''
    return opcode, payload


async def _ws_connect(port: int) -> tuple[asyncio.StreamReader, asyncio.StreamWriter]:
    reader, writer = await asyncio.open_connection('127.0.0.1', port)
    key = base64.b64encode(b'0123456789abcdef').decode('ascii')
    expected_accept = base64.b64encode(hashlib.sha1((key + srv.WS_GUID).encode('ascii')).digest()).decode('ascii')
    req = (
        'GET /ws HTTP/1.1\r\n'
        f'Host: 127.0.0.1:{port}\r\n'
        'Upgrade: websocket\r\n'
        'Connection: Upgrade\r\n'
        f'Sec-WebSocket-Key: {key}\r\n'
        'Sec-WebSocket-Version: 13\r\n'
        '\r\n'
    ).encode('ascii')
    writer.write(req)
    await writer.drain()
    head = await asyncio.wait_for(reader.readuntil(b'\r\n\r\n'), timeout=5.0)
    text = head.decode('latin-1')
    assert '101 Switching Protocols' in text, f'Handshake invalide : {text}'
    assert f'Sec-WebSocket-Accept: {expected_accept}' in text, f'Accept invalide : {text}'
    return reader, writer


class TestWebBridgeStaticAndUnit(unittest.TestCase):
    def test_client_html_budget_and_modern_web_guidance(self) -> None:
        raw = CLIENT_HTML.read_bytes()
        self.assertLess(len(raw), 20_480, f'client.html dépasse 20 Ko ({len(raw)} octets)')
        html = raw.decode('utf-8')

        # Zéro dépendance externe
        self.assertNotRegex(html, r'(?i)<script[^>]+src=["\']https?://')
        self.assertNotRegex(html, r'(?i)<link[^>]+href=["\']https?://')

        # Guides modern-web-guidance (form-factor-adaptation + dark-mode) + PWA + navigation hybride
        for token in (
            'viewport-fit=cover',
            'name="color-scheme"',
            'color-scheme: dark',
            'touch-action: none',
            'pointer: coarse',
            '--target-size: 44px',
            'safe-area-inset-bottom',
            'container: sheet / inline-size',
            'prefers-reduced-motion: reduce',
            'href="/manifest.json"',
            'noindex, nofollow',
            'object-fit: contain',
            '1920, 1080, 92',
            '2560, 1440, 96',
            '1280, 720, 78',
            'Auto (1080p HD)',
            'Ultra (1440p Max)',
            'Éco (720p Mobile)',
            'dpr:',
            'requestFullscreen',
            'exitFullscreen',
            'fullscreenchange',
            'KeyW: 87',
            'KeyZ: 90',
            'ShiftLeft: 16',
            'Digit1: 49',
            'MOVE_VK',
            '!e.repeat',
            'releaseKeys',
            "addEventListener('blur', releaseKeys)",
            'deltaMode',
            'ondblclick',
        ):
            self.assertIn(token, html, f'Jeton manquant dans client.html : {token}')

        # Thèmes et destinations phares
        for dest in (
            'Système solaire',
            'Trous noirs',
            'Exoplanètes',
            'Galaxies',
            'Nurseries',
            'Soleil',
            'Terre',
            'Ceinture de Kuiper',
            'Pluton',
            'Sagittarius A*',
            'Sgr A*',
            'M87*',
            'Gaia BH3',
            'Holmberg 15A',
            'Centaurus A',
            'Proxima du Centaure',
            'Bételgeuse',
            'Andromède',
            'M51',
            'Passé contraint',
            'Laniakea',
            'Orion',
        ):
            self.assertIn(dest, html, f'Destination ou thème manquant : {dest}')

    def test_no_secrets_in_bridge_files(self) -> None:
        for path in (SERVEUR_PY, CLIENT_HTML, LAUNCHER_PS1):
            content = path.read_text(encoding='utf-8')
            self.assertNotRegex(content, r'eyJ[A-Za-z0-9_-]{30,}', f'Jeton JWT suspect dans {path.name}')
            self.assertNotIn('@gmail.com', content.lower(), f'Adresse personnelle dans {path.name}')

    def test_sanitize_client_command(self) -> None:
        # Commandes valides et bornage resize (jusqu'à 2560×1440, q jusqu'à 98)
        resized = json.loads(srv.sanitize_client_command('{"t":"resize","w":9999,"h":50,"q":10}').decode('utf-8'))
        self.assertEqual(resized, {'t': 'resize', 'w': 2560, 'h': 240, 'q': 30})

        resized_hq = json.loads(srv.sanitize_client_command('{"t":"resize","w":2560,"h":1440,"q":96}').decode('utf-8'))
        self.assertEqual(resized_hq, {'t': 'resize', 'w': 2560, 'h': 1440, 'q': 96})

        resized_max = json.loads(srv.sanitize_client_command('{"t":"resize","w":1920,"h":1080,"q":120}').decode('utf-8'))
        self.assertEqual(resized_max, {'t': 'resize', 'w': 1920, 'h': 1080, 'q': 98})

        resized_dpr = json.loads(srv.sanitize_client_command('{"t":"resize","w":2560,"h":1440,"q":92,"dpr":4.2}').decode('utf-8'))
        self.assertEqual(resized_dpr, {'t': 'resize', 'w': 2560, 'h': 1440, 'q': 92, 'dpr': 2.5})

        resized_dpr_lo = json.loads(srv.sanitize_client_command('{"t":"resize","w":1280,"h":720,"q":78,"dpr":0.5}').decode('utf-8'))
        self.assertEqual(resized_dpr_lo, {'t': 'resize', 'w': 1280, 'h': 720, 'q': 78, 'dpr': 1.0})

        goto = json.loads(srv.sanitize_client_command('{"t":"goto","name":"  Pluton  "}').decode('utf-8'))
        self.assertEqual(goto, {'t': 'goto', 'name': 'Pluton'})

        act = json.loads(srv.sanitize_client_command('{"t":"action","cmd":"belts"}').decode('utf-8'))
        self.assertEqual(act, {'t': 'action', 'cmd': 'belts'})

        # Touches clavier VK 1..255 (WASD / ZQSD / Shift / Ctrl / 1..5 / H / Space / flèches)
        for vk in (1, 16, 17, 32, 37, 38, 39, 40, 49, 53, 65, 67, 68, 69, 72, 81, 83, 87, 90, 255):
            k_down = json.loads(srv.sanitize_client_command(json.dumps({'t': 'key', 'vk': vk, 'down': True})).decode('utf-8'))
            self.assertEqual(k_down, {'t': 'key', 'vk': vk, 'down': True})
            k_up = json.loads(srv.sanitize_client_command(json.dumps({'t': 'key', 'vk': vk, 'down': False})).decode('utf-8'))
            self.assertEqual(k_up, {'t': 'key', 'vk': vk, 'down': False})
        for bad_vk in (0, -1, 256, 999, 'abc', None):
            self.assertIsNone(srv.sanitize_client_command(json.dumps({'t': 'key', 'vk': bad_vk, 'down': True})))

        # Rejets sécurité
        self.assertIsNone(srv.sanitize_client_command('{"t":"quit"}'))
        self.assertIsNone(srv.sanitize_client_command('{"t":"action","cmd":"rm_rf"}'))
        self.assertIsNone(srv.sanitize_client_command('{"t":"zoom","factor":-5}'))
        self.assertIsNone(srv.sanitize_client_command('not json'))

    def test_fast_unmask_bytes(self) -> None:
        mask = b'\xa5\x5a\x3c\xc3'
        for n in (0, 1, 3, 4, 5, 17, 257, 1024):
            src = bytes((i * 31 + 7) & 0xFF for i in range(n))
            expected = bytes(b ^ mask[i % 4] for i, b in enumerate(src))
            self.assertEqual(srv._unmask_bytes(src, mask), expected)

    def test_pause_file_ownership_rules(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            pfile = os.path.join(tmp, 'pause_carte.txt')

            # 1. Pause auto web-live posée puis levée
            etat = srv.poser_pause_web_live(pfile)
            self.assertTrue(etat['actif'])
            self.assertEqual(etat['mode'], 'auto')
            self.assertTrue(etat['raison'].startswith('web-live'))
            self.assertTrue(srv.lever_pause_web_live(pfile))
            self.assertFalse(os.path.exists(pfile))

            # 2. Pause manuelle jamais écrasée ni supprimée
            carte.poser_pause('pause manuelle Marc', chemin=pfile, auto=False)
            avant = pathlib.Path(pfile).read_text(encoding='utf-8')
            etat2 = srv.poser_pause_web_live(pfile)
            self.assertEqual(etat2['mode'], 'manuel')
            self.assertEqual(pathlib.Path(pfile).read_text(encoding='utf-8'), avant)
            self.assertFalse(srv.lever_pause_web_live(pfile))
            self.assertTrue(os.path.exists(pfile))

            # 3. Autre pause auto (ex. jeu) jamais supprimée par lever_pause_web_live
            os.remove(pfile)
            carte.poser_pause('jeu:cyberpunk', chemin=pfile, auto=True)
            self.assertFalse(srv.lever_pause_web_live(pfile))
            self.assertTrue(os.path.exists(pfile))


class TestWebBridgeEndToEndCPU(unittest.IsolatedAsyncioTestCase):
    async def test_full_on_demand_lifecycle_and_protocol(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            pause_file = os.path.join(tmp, 'pause_carte.txt')
            cmd_log = os.path.join(tmp, 'engine_cmds.jsonl')
            mock_script = os.path.join(tmp, 'mock_engine.py')
            pathlib.Path(mock_script).write_text(MOCK_ENGINE_CODE, encoding='utf-8')

            # Simule VRAM d'abord occupée (1024 MiB) puis libérée (4096 MiB) — zéro appel nvidia-smi !
            vram_samples = iter([1024.0, 4096.0])
            vram_calls = 0

            def fake_vram() -> float:
                nonlocal vram_calls
                vram_calls += 1
                return next(vram_samples, 4096.0)

            engine_cmd = f'"{sys.executable}" -B "{mock_script}" {{port}} "{cmd_log}"'
            bridge = srv.UniversBridge(
                host='127.0.0.1',
                port=0,
                engine_cmd=engine_cmd,
                pause_file=pause_file,
                idle_timeout=0.8,
                vram_wait_timeout=5.0,
                min_free_vram_mb=3072.0,
                skip_vram_check=False,
                vram_provider=fake_vram,
            )
            port = await bridge.start()
            try:
                # 1. Routes HTTP au repos (0 % GPU, moteur arrêté)
                st_root, hdr_root, body_root = await _http_get(port, '/')
                self.assertEqual(st_root, 200)
                self.assertIn('noindex', hdr_root.get('x-robots-tag', ''))
                self.assertIn(b'Univers', body_root)

                st_man, _, body_man = await _http_get(port, '/manifest.json')
                self.assertEqual(st_man, 200)
                manifest = json.loads(body_man.decode('utf-8'))
                self.assertEqual(manifest['display'], 'standalone')
                self.assertEqual(manifest['short_name'], 'Univers')

                st_h, _, body_h = await _http_get(port, '/health')
                self.assertEqual(st_h, 200)
                health0 = json.loads(body_h.decode('utf-8'))
                self.assertTrue(health0['ok'])
                self.assertFalse(health0['engine_running'])
                self.assertEqual(health0['clients'], 0)
                self.assertEqual(health0['pause_owner'], 'libre')
                self.assertFalse(os.path.exists(pause_file))

                # 2. Connexion WebSocket -> pause auto:web-live + attente VRAM simulée + démarrage faux moteur
                ws_r, ws_w = await _ws_connect(port)
                got_jpeg = False
                got_state = False
                got_status = False
                for _ in range(25):
                    op, payload = await _read_server_ws_frame(ws_r, timeout=5.0)
                    if op == 0x2:
                        self.assertTrue(payload.startswith(b'\xff\xd8'))
                        self.assertTrue(payload.endswith(b'\xff\xd9'))
                        got_jpeg = True
                    elif op == 0x1:
                        obj = json.loads(payload.decode('utf-8'))
                        if obj.get('t') == 'status':
                            got_status = True
                        elif obj.get('target') == 'Terre':
                            got_state = True
                    if got_jpeg and got_state and got_status:
                        break

                self.assertTrue(got_status, 'Aucun message status reçu')
                self.assertTrue(got_state, 'Aucun état JSON moteur reçu')
                self.assertTrue(got_jpeg, 'Aucune trame JPEG binaire reçue')
                self.assertGreaterEqual(vram_calls, 2, 'La boucle d’attente VRAM simulée n’a pas tourné')

                # Vérifie pause_carte.txt actif en mode auto:web-live
                etat_p = carte.lire_etat_pause(pause_file)
                self.assertTrue(etat_p['actif'])
                self.assertEqual(etat_p['mode'], 'auto')
                self.assertTrue(etat_p['raison'].startswith('web-live'))

                # 3. Envoi commandes client + Ping WebSocket + tentative quit bloquée
                ws_w.write(_encode_client_ws_frame(0x9, b'ping42'))
                cmds = [
                    {'t': 'mouse_move', 'x': 120.5, 'y': 340.0},
                    {'t': 'mouse_btn', 'b': 0, 'down': True, 'x': 120.5, 'y': 340.0},
                    {'t': 'wheel', 'dy': 1.5, 'ctrl': False, 'x': 120.5, 'y': 340.0},
                    {'t': 'key', 'vk': 87, 'down': True},   # W maintenu -> doit être relâché à la déconnexion
                    {'t': 'key', 'vk': 16, 'down': True},   # Shift enfoncé puis relâché
                    {'t': 'key', 'vk': 16, 'down': False},
                    {'t': 'orbit', 'dx': 12.0, 'dy': -4.5},
                    {'t': 'zoom', 'factor': 1.25},
                    {'t': 'goto', 'name': 'Ceinture de Kuiper'},
                    {'t': 'action', 'cmd': 'belts'},
                    {'t': 'resize', 'w': 4000, 'h': 100, 'q': 99},
                    {'t': 'quit'},  # doit être filtré côté client !
                ]
                for c in cmds:
                    ws_w.write(_encode_client_ws_frame(0x1, json.dumps(c).encode('utf-8')))
                await ws_w.drain()

                got_pong = False
                for _ in range(15):
                    op, payload = await _read_server_ws_frame(ws_r, timeout=3.0)
                    if op == 0xA and payload == b'ping42':
                        got_pong = True
                        break
                self.assertTrue(got_pong, 'Pong WebSocket non reçu')

                await asyncio.sleep(0.25)
                logged = [json.loads(l) for l in pathlib.Path(cmd_log).read_text(encoding='utf-8').splitlines() if l.strip()]
                types = [m['t'] for m in logged]
                for expected_t in ('mouse_move', 'mouse_btn', 'wheel', 'key', 'orbit', 'zoom', 'goto', 'action', 'resize'):
                    self.assertIn(expected_t, types, f'Commande {expected_t} non transmise au moteur')
                self.assertIn({'t': 'key', 'vk': 87, 'down': True}, logged)
                self.assertIn({'t': 'key', 'vk': 16, 'down': True}, logged)
                self.assertIn({'t': 'key', 'vk': 16, 'down': False}, logged)
                self.assertNotIn('quit', types, 'Un client ne doit pas pouvoir envoyer quit au moteur partagé')
                resize_msg = next(m for m in logged if m['t'] == 'resize')
                self.assertEqual(resize_msg, {'t': 'resize', 'w': 2560, 'h': 240, 'q': 98})

                # 4. Déconnexion -> relâchement auto des touches maintenues + arrêt automatique après idle_timeout + suppression auto:web-live
                ws_w.write(_encode_client_ws_frame(0x8, b''))
                await ws_w.drain()
                ws_w.close()
                await ws_w.wait_closed()

                for _ in range(30):
                    _, _, body_h2 = await _http_get(port, '/health')
                    h2 = json.loads(body_h2.decode('utf-8'))
                    if not h2['engine_running'] and h2['engine_state'] == 'idle' and not os.path.exists(pause_file):
                        break
                    await asyncio.sleep(0.15)

                _, _, body_end = await _http_get(port, '/health')
                h_end = json.loads(body_end.decode('utf-8'))
                self.assertFalse(h_end['engine_running'])
                self.assertEqual(h_end['engine_state'], 'idle')
                self.assertEqual(h_end['pause_owner'], 'libre')
                self.assertFalse(os.path.exists(pause_file), 'pause auto:web-live non levée après inactivité')

                logged_final = [json.loads(l) for l in pathlib.Path(cmd_log).read_text(encoding='utf-8').splitlines() if l.strip()]
                self.assertIn({'t': 'key', 'vk': 87, 'down': False}, logged_final, 'La touche W maintenue doit être relâchée à la déconnexion')
                self.assertIn('quit', [m['t'] for m in logged_final], 'Le pont doit envoyer {"t":"quit"} au moteur')
            finally:
                await bridge.close()

    async def test_manual_pause_preserved_across_session(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            pause_file = os.path.join(tmp, 'pause_carte.txt')
            cmd_log = os.path.join(tmp, 'engine_cmds.jsonl')
            mock_script = os.path.join(tmp, 'mock_engine.py')
            pathlib.Path(mock_script).write_text(MOCK_ENGINE_CODE, encoding='utf-8')

            carte.poser_pause('pause manuelle Marc', chemin=pause_file, auto=False)
            manual_before = pathlib.Path(pause_file).read_text(encoding='utf-8')

            bridge = srv.UniversBridge(
                host='127.0.0.1',
                port=0,
                engine_cmd=f'"{sys.executable}" -B "{mock_script}" {{port}} "{cmd_log}"',
                pause_file=pause_file,
                idle_timeout=0.5,
                skip_vram_check=True,
            )
            port = await bridge.start()
            try:
                ws_r, ws_w = await _ws_connect(port)
                # Attend une trame JPEG pour confirmer le démarrage
                for _ in range(20):
                    op, _ = await _read_server_ws_frame(ws_r, timeout=5.0)
                    if op == 0x2:
                        break
                self.assertEqual(pathlib.Path(pause_file).read_text(encoding='utf-8'), manual_before)
                _, _, body_h = await _http_get(port, '/health')
                self.assertEqual(json.loads(body_h.decode('utf-8'))['pause_owner'], 'manuel')

                ws_w.write(_encode_client_ws_frame(0x8, b''))
                await ws_w.drain()
                ws_w.close()
                await ws_w.wait_closed()

                for _ in range(30):
                    _, _, body_h2 = await _http_get(port, '/health')
                    if json.loads(body_h2.decode('utf-8'))['engine_state'] == 'idle':
                        break
                    await asyncio.sleep(0.15)

                self.assertTrue(os.path.exists(pause_file), 'Une pause manuelle ne doit JAMAIS être supprimée')
                self.assertEqual(pathlib.Path(pause_file).read_text(encoding='utf-8'), manual_before)
            finally:
                await bridge.close()

    async def test_png_lossless_frame_relay_and_health_metrics(self) -> None:
        png_mock_code = r"""
import socket, struct, sys, time
port = int(sys.argv[1])
JPEG_MIN = b'\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00\xff\xd9'
PNG_MIN = b'\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR\x00\x00\x00\x01\x00\x00\x00\x01\x08\x06\x00\x00\x00\x1f\x15\xc4\x89\x00\x00\x00\x00IEND\xaeB`\x82'
s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('127.0.0.1', port))
s.listen(1)
s.settimeout(10.0)
c, _ = s.accept()
c.settimeout(0.2)
c.sendall(struct.pack('<IB', len(JPEG_MIN), 1) + JPEG_MIN)
time.sleep(0.05)
c.sendall(struct.pack('<IB', len(PNG_MIN), 3) + PNG_MIN)
deadline = time.monotonic() + 5.0
buf = b''
while time.monotonic() < deadline:
    try:
        chunk = c.recv(1024)
        if not chunk:
            break
        buf += chunk
        if b'"quit"' in buf:
            break
    except socket.timeout:
        continue
c.close()
s.close()
"""
        with tempfile.TemporaryDirectory() as tmp:
            pause_file = os.path.join(tmp, 'pause_carte.txt')
            mock_script = os.path.join(tmp, 'mock_png_engine.py')
            pathlib.Path(mock_script).write_text(png_mock_code, encoding='utf-8')

            bridge = srv.UniversBridge(
                host='127.0.0.1',
                port=0,
                engine_cmd=f'"{sys.executable}" -B "{mock_script}" {{port}}',
                pause_file=pause_file,
                idle_timeout=0.5,
                skip_vram_check=True,
            )
            port = await bridge.start()
            try:
                ws_r, ws_w = await _ws_connect(port)
                got_png = False
                for _ in range(20):
                    op, payload = await _read_server_ws_frame(ws_r, timeout=5.0)
                    if op == 0x2 and payload.startswith(b'\x89PNG\r\n\x1a\n'):
                        got_png = True
                        break
                self.assertTrue(got_png, 'Trame PNG sans perte (pkt_type=3) non relayée sur WebSocket')

                _, _, body_h = await _http_get(port, '/health')
                h = json.loads(body_h.decode('utf-8'))
                self.assertEqual(h['last_frame_type'], 'png')
                self.assertGreater(h['relay_fps'], 0.0)
                self.assertGreaterEqual(h['frames_relayed'], 2)

                ws_w.write(_encode_client_ws_frame(0x8, b''))
                await ws_w.drain()
                ws_w.close()
                await ws_w.wait_closed()
            finally:
                await bridge.close()


class TestLauncherPowerShell(unittest.TestCase):
    def _find_ps(self) -> str | None:
        return shutil.which('pwsh') or shutil.which('powershell')

    def test_powershell_ast_syntax_and_dry_run(self) -> None:
        ps = self._find_ps()
        if not ps:
            self.skipTest('Aucun interpréteur PowerShell disponible')

        # 1. Vérification syntaxique AST stricte (0 erreur)
        parse_cmd = (
            "$errs = $null; "
            f"[void][System.Management.Automation.Language.Parser]::ParseFile('{LAUNCHER_PS1}', [ref]$null, [ref]$errs); "
            "if ($errs -and $errs.Count -gt 0) { $errs | ForEach-Object { Write-Error $_.Message }; exit 1 }; "
            "Write-Output 'AST_OK'"
        )
        res = subprocess.run([ps, '-NoProfile', '-NonInteractive', '-Command', parse_cmd], capture_output=True, text=True, timeout=15)
        self.assertEqual(res.returncode, 0, f'Erreur syntaxe PowerShell : {res.stderr}')
        self.assertIn('AST_OK', res.stdout)

        # 2. Simulation -InstallerTache -Simuler (ne modifie pas le Planificateur de tâches)
        res2 = subprocess.run(
            [ps, '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', str(LAUNCHER_PS1), '-InstallerTache', '-Simuler'],
            capture_output=True,
            text=True,
            timeout=15,
        )
        self.assertEqual(res2.returncode, 0, f'Échec -InstallerTache -Simuler : {res2.stderr}')
        self.assertIn('[SIMULER]', res2.stdout)
        self.assertIn('Univers-Web-Bridge', res2.stdout)
        self.assertIn('RunLevel=Limited', res2.stdout)

        # 3. Simulation -Demarrer -Simuler avec faux fichier jeton (vérifie que le jeton est masqué)
        with tempfile.TemporaryDirectory() as tmp:
            fake_tok = os.path.join(tmp, 'fake.token')
            secret_sentinel = 'SUPER_SECRET_SENTINEL_99887766'
            pathlib.Path(fake_tok).write_text(secret_sentinel, encoding='utf-8')
            res3 = subprocess.run(
                [
                    ps, '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass',
                    '-File', str(LAUNCHER_PS1),
                    '-Demarrer', '-Simuler',
                    '-TokenFichier', fake_tok,
                    '-CloudflaredExe', sys.executable,  # exécutable existant quelconque en mode -Simuler
                ],
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(res3.returncode, 0, f'Échec -Demarrer -Simuler : {res3.stderr}')
            self.assertNotIn(secret_sentinel, res3.stdout + res3.stderr, 'Le jeton ne doit JAMAIS apparaître en sortie')
            self.assertIn('<MASQUE>', res3.stdout)


if __name__ == '__main__':
    unittest.main(verbosity=2)
