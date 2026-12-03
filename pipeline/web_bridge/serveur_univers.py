#!/usr/bin/env python3
"""Pont Web basse latence (HTTP + WebSocket RFC 6455) pour diffuser UniversPC.exe.

Architecture :
- 100 % bibliothèque standard Python 3.13 (aucune dépendance pip).
- 0 % GPU au repos : le moteur Vulkan `UniversPC.exe --flux-web <port>` n'est lancé
  qu'à la connexion du premier client WebSocket et arrêté proprement après un délai
  d'inactivité (30 s par défaut) lorsque le dernier client se déconnecte.
- Coordination GPU sûre avec le film 20 M : pose `auto:web-live|<horodatage>` via
  `pipeline.fusion.carte.poser_pause` (ne remplace JAMAIS une pause manuelle) et ne
  supprime le fichier à l'arrêt que s'il s'agit bien d'une pause `auto:web-live`.
- Anti-congestion mobile : chaque client possède une case « dernière image JPEG »
  bornée (les trames obsolètes sont remplacées au lieu de s'empiler) et une file
  séparée pour les messages JSON d'état/statut.
"""

from __future__ import annotations

import argparse
import asyncio
import base64
import collections
import hashlib
import inspect
import json
import logging
import math
import os
import pathlib
import shlex
import signal
import socket
import struct
import subprocess
import sys
import time
from typing import Any, Awaitable, Callable

# Permet l'exécution directe `python pipeline/web_bridge/serveur_univers.py`
_REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
if str(_REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(_REPO_ROOT))

from pipeline.fusion import carte  # noqa: E402

LOG = logging.getLogger('univers.web_bridge')

WS_GUID = '258EAFA5-E914-47DA-95CA-C5AB0DC85B11'
PAUSE_RAISON = 'web-live'
MAX_WS_PAYLOAD = 65_536
MAX_ENGINE_FRAME = 24 * 1024 * 1024  # 24 Mio max par trame JPEG/PNG 1440p/JSON
_NO_WIN = getattr(subprocess, 'CREATE_NO_WINDOW', 0)

ALLOWED_CLIENT_COMMANDS: frozenset[str] = frozenset({
    'mouse_move',
    'mouse_btn',
    'wheel',
    'key',
    'text',
    'orbit',
    'zoom',
    'goto',
    'action',
    'resize',
})

ALLOWED_ACTIONS: frozenset[str] = frozenset({
    'pause_time',
    'cinema',
    'belts',
    'past',
    'desi',
    'planck',
    'reset',
})

_ICON_SVG = (
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 192 192">'
    '<rect width="192" height="192" rx="40" fill="#05070d"/>'
    '<ellipse cx="96" cy="96" rx="68" ry="24" transform="rotate(-24 96 96)" '
    'fill="none" stroke="#56b4e9" stroke-width="6" opacity="0.85"/>'
    '<circle cx="96" cy="96" r="24" fill="#e69f00"/>'
    '<circle cx="144" cy="70" r="6" fill="#f0f4ff"/>'
    '</svg>'
)
_ICON_DATA_URI = 'data:image/svg+xml;base64,' + base64.b64encode(_ICON_SVG.encode('utf-8')).decode('ascii')

MANIFEST_BYTES: bytes = json.dumps(
    {
        'name': 'Univers — Atlas scientifique temps réel',
        'short_name': 'Univers',
        'description': 'Diffusion directe du moteur scientifique PC UniversPC sur la RTX 5080.',
        'start_url': '/',
        'scope': '/',
        'display': 'standalone',
        'orientation': 'any',
        'background_color': '#05070d',
        'theme_color': '#05070d',
        'icons': [
            {'src': _ICON_DATA_URI, 'sizes': '192x192', 'type': 'image/svg+xml', 'purpose': 'any maskable'},
            {'src': _ICON_DATA_URI, 'sizes': '512x512', 'type': 'image/svg+xml', 'purpose': 'any maskable'},
        ],
    },
    ensure_ascii=False,
    separators=(',', ':'),
).encode('utf-8')


def poser_pause_web_live(pause_file: str) -> dict[str, Any]:
    """Pose `auto:web-live|<horodatage>` sans jamais écraser une pause manuelle."""
    etat = carte.lire_etat_pause(pause_file)
    if etat['actif'] and etat['mode'] == 'manuel':
        return etat
    carte.poser_pause(PAUSE_RAISON, chemin=pause_file, auto=True)
    return carte.lire_etat_pause(pause_file)


def lever_pause_web_live(pause_file: str) -> bool:
    """Lève la pause uniquement si elle est en mode auto et appartient à `web-live`."""
    etat = carte.lire_etat_pause(pause_file)
    if not etat['actif'] or etat['mode'] != 'auto':
        return False
    if not etat['raison'].startswith(PAUSE_RAISON):
        return False
    sig = inspect.signature(carte.lever_pause)
    if 'prefixe_auto' in sig.parameters:
        return bool(carte.lever_pause(pause_file, seulement_si_auto=True, prefixe_auto=f'auto:{PAUSE_RAISON}'))
    return bool(carte.lever_pause(pause_file, seulement_si_auto=True))


def _query_free_vram_mb_sync() -> float | None:
    """Interroge `nvidia-smi` pour la VRAM libre (MiB) sans fenêtre console."""
    try:
        res = subprocess.run(
            ['nvidia-smi', '--query-gpu=memory.free', '--format=csv,noheader,nounits'],
            capture_output=True,
            text=True,
            errors='replace',
            timeout=5,
            creationflags=_NO_WIN,
        )
        if res.returncode != 0:
            return None
        for line in res.stdout.splitlines():
            txt = line.strip()
            if txt:
                return float(txt.split(',')[0].strip())
    except Exception:
        return None
    return None


def _pick_free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(('127.0.0.1', 0))
        return int(s.getsockname()[1])


def _configure_low_latency_socket(writer: asyncio.StreamWriter, rcvbuf_bytes: int = 0) -> None:
    """Active TCP_NODELAY (anti-Nagle 200 ms Windows) et ajuste SO_RCVBUF si demandé."""
    sock = writer.get_extra_info('socket')
    if sock is None:
        return
    try:
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    except (OSError, AttributeError):
        pass
    if rcvbuf_bytes > 0:
        try:
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf_bytes)
        except (OSError, AttributeError):
            pass


def _split_cmd(cmd_template: str, port: int) -> list[str]:
    formatted = cmd_template.format(port=port)
    parts = shlex.split(formatted, posix=(os.name != 'nt'))
    cleaned: list[str] = []
    for p in parts:
        if len(p) >= 2 and ((p[0] == '"' and p[-1] == '"') or (p[0] == "'" and p[-1] == "'")):
            cleaned.append(p[1:-1])
        else:
            cleaned.append(p)
    return cleaned


def _finite_float(val: Any, default: float = 0.0) -> float:
    try:
        f = float(val)
        return f if math.isfinite(f) else default
    except (TypeError, ValueError):
        return default


def _clamp_int(val: Any, lo: int, hi: int, default: int) -> int:
    try:
        n = int(round(float(val)))
    except (TypeError, ValueError):
        return default
    return max(lo, min(hi, n))


def sanitize_client_command(raw_text: str) -> bytes | None:
    """Valide et normalise une commande JSON venant d'un client WebSocket."""
    try:
        msg = json.loads(raw_text)
    except (json.JSONDecodeError, TypeError):
        return None
    if not isinstance(msg, dict):
        return None

    t = msg.get('t')
    if not isinstance(t, str) or t not in ALLOWED_CLIENT_COMMANDS:
        return None

    out: dict[str, Any]
    if t == 'mouse_move':
        out = {'t': t, 'x': _finite_float(msg.get('x')), 'y': _finite_float(msg.get('y'))}
    elif t == 'mouse_btn':
        b = _clamp_int(msg.get('b'), 0, 2, 0)
        out = {
            't': t,
            'b': b,
            'down': bool(msg.get('down', False)),
            'x': _finite_float(msg.get('x')),
            'y': _finite_float(msg.get('y')),
        }
    elif t == 'wheel':
        out = {
            't': t,
            'dy': max(-1000.0, min(1000.0, _finite_float(msg.get('dy')))),
            'ctrl': bool(msg.get('ctrl', False)),
            'x': _finite_float(msg.get('x')),
            'y': _finite_float(msg.get('y')),
        }
    elif t == 'key':
        try:
            vk_f = float(msg.get('vk'))
            if not math.isfinite(vk_f):
                return None
            vk = int(round(vk_f))
        except (TypeError, ValueError, OverflowError):
            return None
        if vk < 1 or vk > 255:
            return None
        out = {'t': t, 'vk': vk, 'down': bool(msg.get('down', False))}
    elif t == 'text':
        s = msg.get('s')
        if not isinstance(s, str) or not s:
            return None
        out = {'t': t, 's': s[:64]}
    elif t == 'orbit':
        out = {
            't': t,
            'dx': max(-4000.0, min(4000.0, _finite_float(msg.get('dx')))),
            'dy': max(-4000.0, min(4000.0, _finite_float(msg.get('dy')))),
        }
    elif t == 'zoom':
        factor = _finite_float(msg.get('factor'), 1.0)
        if factor <= 0.0:
            return None
        out = {'t': t, 'factor': max(0.1, min(10.0, factor))}
    elif t == 'goto':
        name = msg.get('name')
        if not isinstance(name, str):
            return None
        name = name.strip()[:128]
        if not name:
            return None
        out = {'t': t, 'name': name}
    elif t == 'action':
        cmd = msg.get('cmd')
        if not isinstance(cmd, str) or cmd not in ALLOWED_ACTIONS:
            return None
        out = {'t': t, 'cmd': cmd}
    elif t == 'resize':
        out = {
            't': t,
            'w': _clamp_int(msg.get('w'), 320, 2560, 1280),
            'h': _clamp_int(msg.get('h'), 240, 1440, 720),
            'q': _clamp_int(msg.get('q'), 30, 98, 92),
        }
        if 'dpr' in msg:
            out['dpr'] = round(max(1.0, min(2.5, _finite_float(msg.get('dpr'), 1.0))), 2)
    else:
        return None

    return (json.dumps(out, ensure_ascii=False, separators=(',', ':')) + '\n').encode('utf-8')


def encode_ws_frame(opcode: int, payload: bytes) -> bytes:
    """Encode une trame WebSocket RFC 6455 (serveur -> client, non masquée)."""
    n = len(payload)
    header = bytearray()
    header.append(0x80 | (opcode & 0x0F))
    if n < 126:
        header.append(n)
    elif n < 65_536:
        header.append(126)
        header.extend(struct.pack('!H', n))
    else:
        header.append(127)
        header.extend(struct.pack('!Q', n))
    return bytes(header) + payload


def _unmask_bytes(data: bytes, mask: bytes) -> bytes:
    """Démasquage RFC 6455 rapide en stdlib pure via XOR entier grand mot."""
    n = len(data)
    if n == 0:
        return b''
    repeated = (mask * (n // 4 + 1))[:n]
    return (int.from_bytes(data, 'little') ^ int.from_bytes(repeated, 'little')).to_bytes(n, 'little')


async def read_ws_message(
    reader: asyncio.StreamReader,
    writer: asyncio.StreamWriter,
    max_size: int = MAX_WS_PAYLOAD,
) -> tuple[int, bytes] | None:
    """Lit un message WebSocket complet (gère fragmentation, ping/pong et close)."""
    fragments: list[bytes] = []
    data_opcode: int | None = None
    total_len = 0

    while True:
        try:
            hdr = await reader.readexactly(2)
        except (asyncio.IncompleteReadError, ConnectionError, OSError):
            return None

        b0, b1 = hdr[0], hdr[1]
        fin = bool(b0 & 0x80)
        opcode = b0 & 0x0F
        masked = bool(b1 & 0x80)
        length = b1 & 0x7F

        if length == 126:
            try:
                (length,) = struct.unpack('!H', await reader.readexactly(2))
            except (asyncio.IncompleteReadError, ConnectionError, OSError):
                return None
        elif length == 127:
            try:
                (length,) = struct.unpack('!Q', await reader.readexactly(8))
            except (asyncio.IncompleteReadError, ConnectionError, OSError):
                return None

        if length > max_size or total_len + length > max_size:
            return None

        mask_key = b''
        if masked:
            try:
                mask_key = await reader.readexactly(4)
            except (asyncio.IncompleteReadError, ConnectionError, OSError):
                return None

        try:
            payload = await reader.readexactly(length) if length else b''
        except (asyncio.IncompleteReadError, ConnectionError, OSError):
            return None

        if masked:
            payload = _unmask_bytes(payload, mask_key)

        # Trames de contrôle (peuvent s'intercaler entre fragments)
        if opcode == 0x8:  # Close
            try:
                writer.write(encode_ws_frame(0x8, payload[:2]))
                await writer.drain()
            except Exception:
                pass
            return None
        if opcode == 0x9:  # Ping -> Pong immédiat
            try:
                writer.write(encode_ws_frame(0xA, payload[:125]))
                await writer.drain()
            except Exception:
                return None
            continue
        if opcode == 0xA:  # Pong
            continue

        if opcode in (0x1, 0x2):
            if data_opcode is not None:
                return None
            data_opcode = opcode
            fragments.append(payload)
            total_len += len(payload)
        elif opcode == 0x0:
            if data_opcode is None:
                return None
            fragments.append(payload)
            total_len += len(payload)
        else:
            return None

        if fin:
            return (data_opcode, b''.join(fragments))


class WSClient:
    """Représente un client WebSocket avec dépôt JPEG non bloquant (drop-old)."""

    def __init__(self, writer: asyncio.StreamWriter, peer: str) -> None:
        self.writer = writer
        self.peer = peer
        self.closed = False
        self.held_vks: set[int] = set()
        self._latest_jpeg: bytes | None = None
        self._text_queue: asyncio.Queue[str] = asyncio.Queue(maxsize=64)
        self._wake = asyncio.Event()
        self._sender_task: asyncio.Task[None] | None = None

    def start(self) -> None:
        self._sender_task = asyncio.create_task(self._sender_loop(), name=f'ws-send-{self.peer}')

    def push_jpeg(self, jpeg: bytes) -> None:
        if self.closed:
            return
        self._latest_jpeg = jpeg
        self._wake.set()

    def push_text(self, text: str) -> None:
        if self.closed:
            return
        if self._text_queue.full():
            try:
                self._text_queue.get_nowait()
            except asyncio.QueueEmpty:
                pass
        try:
            self._text_queue.put_nowait(text)
        except asyncio.QueueFull:
            pass
        self._wake.set()

    async def _sender_loop(self) -> None:
        try:
            while not self.closed:
                await self._wake.wait()
                self._wake.clear()

                while not self._text_queue.empty() and not self.closed:
                    txt = self._text_queue.get_nowait()
                    self.writer.write(encode_ws_frame(0x1, txt.encode('utf-8')))
                    await self.writer.drain()

                jpeg = self._latest_jpeg
                if jpeg is not None and not self.closed:
                    self._latest_jpeg = None
                    self.writer.write(encode_ws_frame(0x2, jpeg))
                    await self.writer.drain()
        except (ConnectionError, OSError, asyncio.CancelledError):
            pass
        finally:
            self.closed = True

    async def close(self) -> None:
        if self.closed:
            return
        self.closed = True
        self._wake.set()
        if self._sender_task is not None:
            self._sender_task.cancel()
            try:
                await self._sender_task
            except (asyncio.CancelledError, Exception):
                pass
        try:
            self.writer.close()
            await self.writer.wait_closed()
        except Exception:
            pass


class UniversBridge:
    """Serveur HTTP + WebSocket orchestrant `UniversPC.exe --flux-web` à la demande."""

    def __init__(
        self,
        *,
        host: str = '127.0.0.1',
        port: int = 8765,
        engine_port: int = 0,
        engine_exe: str | None = None,
        engine_cwd: str | None = None,
        engine_cmd: str | None = None,
        client_html_path: str | pathlib.Path | None = None,
        pause_file: str | None = None,
        idle_timeout: float = 30.0,
        vram_wait_timeout: float = 20.0,
        min_free_vram_mb: float = 3072.0,
        engine_connect_timeout: float = 15.0,
        skip_vram_check: bool = False,
        vram_provider: Callable[[], float | None] | Callable[[], Awaitable[float | None]] | None = None,
    ) -> None:
        self.host = host
        self.port = port
        self.configured_engine_port = engine_port
        pc_dir = os.environ.get('UNIVERS_PC_DIR', '').strip() or str(_REPO_ROOT / 'donnees' / 'pc')
        self.engine_exe = engine_exe or str(pathlib.Path(pc_dir) / 'UniversPC.exe')
        self.engine_cwd = engine_cwd or str(pathlib.Path(self.engine_exe).parent)
        self.engine_cmd = engine_cmd
        self.client_html_path = pathlib.Path(
            client_html_path or (pathlib.Path(__file__).resolve().parent / 'client.html')
        )
        self.pause_file = pause_file or carte.PAUSE
        self.idle_timeout = max(0.1, float(idle_timeout))
        self.vram_wait_timeout = max(0.0, float(vram_wait_timeout))
        self.min_free_vram_mb = float(min_free_vram_mb)
        self.engine_connect_timeout = max(1.0, float(engine_connect_timeout))
        self.skip_vram_check = bool(skip_vram_check or (engine_cmd is not None and vram_provider is None))
        self.vram_provider = vram_provider

        self.server: asyncio.AbstractServer | None = None
        self.bound_port: int = port
        self.clients: set[WSClient] = set()

        self.engine_state: str = 'idle'  # idle | starting | running | stopping
        self.engine_port: int | None = None
        self.engine_proc: asyncio.subprocess.Process | None = None
        self.engine_reader: asyncio.StreamReader | None = None
        self.engine_writer: asyncio.StreamWriter | None = None
        self._engine_reader_task: asyncio.Task[None] | None = None
        self._engine_stdout_task: asyncio.Task[None] | None = None
        self._idle_timer_task: asyncio.Task[None] | None = None
        self._idle_since: float | None = None
        self._lifecycle_lock = asyncio.Lock()
        self._engine_write_lock = asyncio.Lock()

        self.last_state_json: str | None = None
        self.last_jpeg: bytes | None = None
        self.last_frame_type: str | None = None
        self.frames_relayed: int = 0
        self._frame_timestamps: collections.deque[float] = collections.deque()
        self.last_error: str = ''

    async def start(self) -> int:
        self.server = await asyncio.start_server(self._handle_connection, self.host, self.port)
        sock = self.server.sockets[0]
        self.bound_port = int(sock.getsockname()[1])
        LOG.info('Pont Web Univers démarré sur http://%s:%d (moteur à la demande)', self.host, self.bound_port)
        return self.bound_port

    async def close(self) -> None:
        if self._idle_timer_task is not None:
            self._idle_timer_task.cancel()
            try:
                await self._idle_timer_task
            except asyncio.CancelledError:
                pass
            self._idle_timer_task = None

        if self.server is not None:
            self.server.close()
            await self.server.wait_closed()
            self.server = None

        for client in list(self.clients):
            await client.close()
        self.clients.clear()

        await self.stop_engine()

    def _broadcast_status(self, phase: str, msg: str, **extra: Any) -> None:
        payload = {'t': 'status', 'phase': phase, 'msg': msg}
        payload.update(extra)
        txt = json.dumps(payload, ensure_ascii=False, separators=(',', ':'))
        for c in list(self.clients):
            c.push_text(txt)

    def health_payload(self) -> dict[str, Any]:
        etat_pause = carte.lire_etat_pause(self.pause_file)
        if not etat_pause['actif']:
            pause_owner = 'libre'
        elif etat_pause['mode'] == 'manuel':
            pause_owner = 'manuel'
        else:
            pause_owner = f"auto:{etat_pause['raison']}"

        idle_seconds: float | None = None
        if self._idle_since is not None and not self.clients and self.engine_state in ('running', 'starting'):
            idle_seconds = round(max(0.0, time.monotonic() - self._idle_since), 2)

        now = time.monotonic()
        cutoff = now - 2.0
        while self._frame_timestamps and self._frame_timestamps[0] < cutoff:
            self._frame_timestamps.popleft()
        if not self._frame_timestamps:
            relay_fps = 0.0
        else:
            span = min(2.0, max(0.5, now - self._frame_timestamps[0])) if len(self._frame_timestamps) >= 2 else 2.0
            relay_fps = round(len(self._frame_timestamps) / span, 2)

        return {
            'ok': True,
            'engine_running': self.engine_state == 'running' and self.engine_proc is not None and self.engine_proc.returncode is None,
            'engine_state': self.engine_state,
            'clients': len(self.clients),
            'pause_owner': pause_owner,
            'idle_seconds': idle_seconds,
            'idle_timeout': self.idle_timeout,
            'frames_relayed': self.frames_relayed,
            'last_frame_type': self.last_frame_type,
            'relay_fps': relay_fps,
        }

    async def _query_free_vram_mb(self) -> float | None:
        if self.vram_provider is not None:
            res = self.vram_provider()
            if inspect.isawaitable(res):
                return await res
            return res
        return await asyncio.to_thread(_query_free_vram_mb_sync)

    async def _wait_for_vram(self) -> None:
        if self.skip_vram_check or self.vram_wait_timeout <= 0.0:
            return
        deadline = time.monotonic() + self.vram_wait_timeout
        while True:
            free_mb = await self._query_free_vram_mb()
            if free_mb is None:
                LOG.warning('nvidia-smi indisponible — poursuite du démarrage moteur sans attente VRAM')
                return
            if free_mb >= self.min_free_vram_mb:
                LOG.info('VRAM libre suffisante : %.0f MiB >= %.0f MiB', free_mb, self.min_free_vram_mb)
                return
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                LOG.warning(
                    'Délai attente VRAM expiré (%.0f MiB libres < %.0f MiB) — tentative de lancement',
                    free_mb,
                    self.min_free_vram_mb,
                )
                return
            self._broadcast_status(
                'pausing_gpu',
                f'Libération de la RTX 5080 ({free_mb:.0f} Mo libres)…',
                vram_free_mb=round(free_mb),
            )
            await asyncio.sleep(min(0.5, remaining))

    async def _drain_engine_stdout(self, stream: asyncio.StreamReader | None) -> None:
        if stream is None:
            return
        try:
            while True:
                line = await stream.readline()
                if not line:
                    break
                txt = line.decode('utf-8', errors='replace').rstrip()
                if txt:
                    LOG.info('[moteur] %s', txt)
        except (asyncio.CancelledError, ConnectionError, OSError):
            pass

    async def ensure_engine_started(self) -> bool:
        """Démarre le moteur à la demande si nécessaire (protégé par verrou)."""
        if self._idle_timer_task is not None:
            self._idle_timer_task.cancel()
            try:
                await self._idle_timer_task
            except asyncio.CancelledError:
                pass
            self._idle_timer_task = None
            self._idle_since = None

        async with self._lifecycle_lock:
            if (
                self.engine_state == 'running'
                and self.engine_proc is not None
                and self.engine_proc.returncode is None
                and self.engine_writer is not None
            ):
                return True

            if not self.clients:
                return False

            self.engine_state = 'starting'
            self.last_error = ''
            self._broadcast_status('pausing_gpu', 'Mise en pause du calcul 20 M sur la RTX 5080…')
            poser_pause_web_live(self.pause_file)

            await self._wait_for_vram()

            if not self.clients:
                self.engine_state = 'idle'
                lever_pause_web_live(self.pause_file)
                return False

            port = self.configured_engine_port or _pick_free_port()
            self.engine_port = port

            if self.engine_cmd:
                cmd = _split_cmd(self.engine_cmd, port)
                cwd = self.engine_cwd if (self.engine_cwd and os.path.isdir(self.engine_cwd)) else str(_REPO_ROOT)
            else:
                if not os.path.isfile(self.engine_exe):
                    self.last_error = f'Exécutable introuvable : {self.engine_exe}'
                    LOG.error(self.last_error)
                    self.engine_state = 'idle'
                    self._broadcast_status('error', self.last_error)
                    lever_pause_web_live(self.pause_file)
                    return False
                cmd = [self.engine_exe, '--flux-web', str(port)]
                cwd = self.engine_cwd if os.path.isdir(self.engine_cwd) else str(pathlib.Path(self.engine_exe).parent)

            self._broadcast_status('starting_engine', 'Lancement du moteur scientifique PC (Vulkan)…')
            LOG.info('Démarrage moteur : %s (cwd=%s)', cmd, cwd)

            try:
                self.engine_proc = await asyncio.create_subprocess_exec(
                    *cmd,
                    cwd=cwd,
                    stdin=asyncio.subprocess.DEVNULL,
                    stdout=asyncio.subprocess.PIPE,
                    stderr=asyncio.subprocess.STDOUT,
                    creationflags=_NO_WIN,
                )
            except Exception as exc:
                self.last_error = f'Échec lancement moteur : {exc}'
                LOG.error(self.last_error)
                self.engine_state = 'idle'
                self.engine_proc = None
                self._broadcast_status('error', self.last_error)
                lever_pause_web_live(self.pause_file)
                return False

            self._engine_stdout_task = asyncio.create_task(
                self._drain_engine_stdout(self.engine_proc.stdout),
                name='engine-stdout',
            )

            # Connexion TCP loopback avec nouvelles tentatives
            deadline = time.monotonic() + self.engine_connect_timeout
            reader: asyncio.StreamReader | None = None
            writer: asyncio.StreamWriter | None = None
            while time.monotonic() < deadline:
                if self.engine_proc.returncode is not None:
                    self.last_error = f'Le moteur s’est fermé avant connexion (code {self.engine_proc.returncode})'
                    break
                try:
                    reader, writer = await asyncio.wait_for(
                        asyncio.open_connection('127.0.0.1', port),
                        timeout=1.0,
                    )
                    break
                except (ConnectionRefusedError, OSError, asyncio.TimeoutError):
                    await asyncio.sleep(0.12)

            if reader is None or writer is None:
                if not self.last_error:
                    self.last_error = f'Impossible de joindre le flux moteur sur 127.0.0.1:{port}'
                LOG.error(self.last_error)
                self._broadcast_status('error', self.last_error)
                await self._terminate_engine_unlocked()
                lever_pause_web_live(self.pause_file)
                self.engine_state = 'idle'
                return False

            _configure_low_latency_socket(writer, rcvbuf_bytes=4 * 1024 * 1024)
            self.engine_reader = reader
            self.engine_writer = writer
            self.engine_state = 'running'
            self._engine_reader_task = asyncio.create_task(self._engine_read_loop(), name='engine-read')
            self._broadcast_status('live', 'Flux temps réel connecté')
            LOG.info('Flux moteur connecté sur 127.0.0.1:%d', port)
            return True

    async def _engine_read_loop(self) -> None:
        reader = self.engine_reader
        if reader is None:
            return
        try:
            while True:
                hdr = await reader.readexactly(5)
                payload_len, pkt_type = struct.unpack('<IB', hdr)
                if payload_len > MAX_ENGINE_FRAME:
                    LOG.error('Paquet moteur surdimensionné : %d octets', payload_len)
                    break
                payload = await reader.readexactly(payload_len) if payload_len else b''

                if pkt_type in (1, 3):  # 1 = JPEG 4:4:4 rapide, 3 = PNG sans perte au repos
                    self.last_jpeg = payload
                    self.last_frame_type = 'png' if pkt_type == 3 else 'jpeg'
                    self.frames_relayed += 1
                    now = time.monotonic()
                    self._frame_timestamps.append(now)
                    cutoff = now - 2.0
                    while self._frame_timestamps and self._frame_timestamps[0] < cutoff:
                        self._frame_timestamps.popleft()
                    for client in list(self.clients):
                        client.push_jpeg(payload)
                elif pkt_type == 2:  # JSON état
                    txt = payload.decode('utf-8', errors='replace')
                    self.last_state_json = txt
                    for client in list(self.clients):
                        client.push_text(txt)
                else:
                    LOG.debug('Type de paquet moteur ignoré : %d', pkt_type)
        except asyncio.CancelledError:
            raise
        except (asyncio.IncompleteReadError, ConnectionError, OSError):
            LOG.info('Flux TCP moteur fermé')
        except Exception as exc:
            LOG.exception('Erreur lecture flux moteur : %s', exc)
        finally:
            if self.engine_state != 'stopping':
                await self._handle_unexpected_engine_exit()

    async def _handle_unexpected_engine_exit(self) -> None:
        async with self._lifecycle_lock:
            if self.engine_state == 'stopping':
                return
            await self._terminate_engine_unlocked(skip_reader_cancel=True)
            self.engine_state = 'idle'
            if self.clients:
                self._broadcast_status('disconnected', 'Moteur arrêté — rechargez pour relancer')
            else:
                lever_pause_web_live(self.pause_file)

    async def send_engine_command(self, line_bytes: bytes) -> bool:
        writer = self.engine_writer
        if writer is None or self.engine_state != 'running':
            return False
        async with self._engine_write_lock:
            if self.engine_writer is None:
                return False
            try:
                self.engine_writer.write(line_bytes)
                await self.engine_writer.drain()
                return True
            except (ConnectionError, OSError):
                return False

    def _schedule_idle_shutdown(self) -> None:
        if self.clients:
            return
        if self.engine_state not in ('running', 'starting'):
            return
        if self._idle_timer_task is not None and not self._idle_timer_task.done():
            return
        self._idle_since = time.monotonic()
        self._idle_timer_task = asyncio.create_task(self._idle_shutdown_worker(), name='idle-shutdown')
        LOG.info('Aucun client connecté — arrêt moteur programmé dans %.1f s', self.idle_timeout)

    async def _idle_shutdown_worker(self) -> None:
        try:
            await asyncio.sleep(self.idle_timeout)
            if not self.clients:
                LOG.info('Délai d’inactivité atteint (%.1f s) — arrêt du moteur et reprise 20 M', self.idle_timeout)
                await self.stop_engine()
        except asyncio.CancelledError:
            pass
        finally:
            self._idle_timer_task = None

    async def _terminate_engine_unlocked(self, *, skip_reader_cancel: bool = False) -> None:
        proc = self.engine_proc
        if self.engine_writer is not None:
            try:
                self.engine_writer.write(b'{"t":"quit"}\n')
                await asyncio.wait_for(self.engine_writer.drain(), timeout=1.0)
                if self.engine_writer.can_write_eof():
                    self.engine_writer.write_eof()
            except Exception:
                pass

        # Laisser le moteur lire {"t":"quit"} et fermer proprement pendant que _engine_reader_task draine le flux.
        if proc is not None and proc.returncode is None:
            try:
                await asyncio.wait_for(proc.wait(), timeout=5.0)
            except asyncio.TimeoutError:
                pass

        if self.engine_writer is not None:
            try:
                self.engine_writer.close()
                await asyncio.wait_for(self.engine_writer.wait_closed(), timeout=1.0)
            except Exception:
                pass
            self.engine_writer = None
        self.engine_reader = None

        if not skip_reader_cancel and self._engine_reader_task is not None:
            self._engine_reader_task.cancel()
            try:
                await self._engine_reader_task
            except (asyncio.CancelledError, Exception):
                pass
            self._engine_reader_task = None

        self.engine_proc = None
        if proc is not None and proc.returncode is None:
            try:
                await asyncio.wait_for(proc.wait(), timeout=2.0)
            except asyncio.TimeoutError:
                LOG.warning('Arrêt gracieux expiré — terminaison du processus moteur')
                try:
                    proc.terminate()
                    await asyncio.wait_for(proc.wait(), timeout=2.0)
                except asyncio.TimeoutError:
                    proc.kill()
                    await proc.wait()
                except ProcessLookupError:
                    pass

        if self._engine_stdout_task is not None:
            self._engine_stdout_task.cancel()
            try:
                await self._engine_stdout_task
            except (asyncio.CancelledError, Exception):
                pass
            self._engine_stdout_task = None

        self.engine_port = None
        self.last_jpeg = None
        self.last_frame_type = None
        self._frame_timestamps.clear()
        self.last_state_json = None

    async def stop_engine(self) -> None:
        async with self._lifecycle_lock:
            was_active = self.engine_state != 'idle' or self.engine_proc is not None
            self.engine_state = 'stopping'
            await self._terminate_engine_unlocked()
            self.engine_state = 'idle'
            self._idle_since = None
            if was_active:
                released = lever_pause_web_live(self.pause_file)
                LOG.info('Moteur arrêté (pause auto:web-live levée=%s)', released)

    async def _send_http(
        self,
        writer: asyncio.StreamWriter,
        status: str,
        body: bytes,
        content_type: str,
        extra_headers: dict[str, str] | None = None,
    ) -> None:
        headers = {
            'Content-Type': content_type,
            'Content-Length': str(len(body)),
            'Connection': 'close',
            'Cache-Control': 'no-cache, no-store, must-revalidate',
            'X-Content-Type-Options': 'nosniff',
            'X-Robots-Tag': 'noindex, nofollow',
        }
        if extra_headers:
            headers.update(extra_headers)
        lines = [f'HTTP/1.1 {status}'] + [f'{k}: {v}' for k, v in headers.items()]
        raw = ('\r\n'.join(lines) + '\r\n\r\n').encode('ascii') + body
        writer.write(raw)
        await writer.drain()

    async def _handle_connection(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        peer_info = writer.get_extra_info('peername')
        peer = f'{peer_info[0]}:{peer_info[1]}' if isinstance(peer_info, tuple) else str(peer_info)
        try:
            raw_req = await asyncio.wait_for(reader.readuntil(b'\r\n\r\n'), timeout=10.0)
        except Exception:
            try:
                writer.close()
                await writer.wait_closed()
            except Exception:
                pass
            return

        head_text = raw_req.decode('latin-1', errors='replace')
        lines = head_text.split('\r\n')
        if not lines:
            writer.close()
            return
        parts = lines[0].split(' ')
        if len(parts) < 2:
            await self._send_http(writer, '400 Bad Request', b'Bad Request', 'text/plain; charset=utf-8')
            writer.close()
            return

        method, raw_path = parts[0].upper(), parts[1]
        path = raw_path.split('?', 1)[0]
        headers: dict[str, str] = {}
        for line in lines[1:]:
            if ':' in line:
                k, v = line.split(':', 1)
                headers[k.strip().lower()] = v.strip()

        if method not in ('GET', 'HEAD'):
            await self._send_http(writer, '405 Method Not Allowed', b'Method Not Allowed', 'text/plain; charset=utf-8')
            writer.close()
            return

        if path == '/ws' and headers.get('upgrade', '').lower() == 'websocket':
            await self._handle_websocket(reader, writer, headers, peer)
            return

        if path in ('/', '/index.html'):
            try:
                html_bytes = self.client_html_path.read_bytes()
            except OSError:
                await self._send_http(writer, '500 Internal Server Error', b'client.html introuvable', 'text/plain; charset=utf-8')
            else:
                body = b'' if method == 'HEAD' else html_bytes
                await self._send_http(
                    writer,
                    '200 OK',
                    body,
                    'text/html; charset=utf-8',
                    {'Content-Length': str(len(html_bytes))},
                )
        elif path == '/manifest.json':
            body = b'' if method == 'HEAD' else MANIFEST_BYTES
            await self._send_http(
                writer,
                '200 OK',
                body,
                'application/manifest+json; charset=utf-8',
                {'Content-Length': str(len(MANIFEST_BYTES))},
            )
        elif path == '/health':
            payload = json.dumps(self.health_payload(), ensure_ascii=False).encode('utf-8')
            body = b'' if method == 'HEAD' else payload
            await self._send_http(
                writer,
                '200 OK',
                body,
                'application/json; charset=utf-8',
                {'Content-Length': str(len(payload))},
            )
        elif path == '/robots.txt':
            robots = b'User-agent: *\nDisallow: /\n'
            await self._send_http(writer, '200 OK', b'' if method == 'HEAD' else robots, 'text/plain; charset=utf-8')
        else:
            await self._send_http(writer, '404 Not Found', b'Not Found', 'text/plain; charset=utf-8')

        try:
            writer.close()
            await writer.wait_closed()
        except Exception:
            pass

    async def _handle_websocket(
        self,
        reader: asyncio.StreamReader,
        writer: asyncio.StreamWriter,
        headers: dict[str, str],
        peer: str,
    ) -> None:
        ws_key = headers.get('sec-websocket-key', '')
        if not ws_key:
            await self._send_http(writer, '400 Bad Request', b'Missing Sec-WebSocket-Key', 'text/plain; charset=utf-8')
            writer.close()
            return

        _configure_low_latency_socket(writer)
        accept = base64.b64encode(hashlib.sha1((ws_key + WS_GUID).encode('ascii')).digest()).decode('ascii')
        resp = (
            'HTTP/1.1 101 Switching Protocols\r\n'
            'Upgrade: websocket\r\n'
            'Connection: Upgrade\r\n'
            f'Sec-WebSocket-Accept: {accept}\r\n'
            '\r\n'
        ).encode('ascii')
        writer.write(resp)
        await writer.drain()

        client = WSClient(writer, peer)
        client.start()
        self.clients.add(client)
        LOG.info('Client WebSocket connecté : %s (total=%d)', peer, len(self.clients))

        start_task = asyncio.create_task(self.ensure_engine_started(), name='ensure-engine')
        if self.last_state_json:
            client.push_text(self.last_state_json)
        if self.last_jpeg:
            client.push_jpeg(self.last_jpeg)

        try:
            while not client.closed:
                msg = await read_ws_message(reader, writer)
                if msg is None:
                    break
                opcode, payload = msg
                if opcode != 0x1:
                    continue
                line_bytes = sanitize_client_command(payload.decode('utf-8', errors='replace'))
                if line_bytes is not None:
                    if b'"t":"key"' in line_bytes:
                        try:
                            km = json.loads(line_bytes.decode('utf-8'))
                            vk = int(km.get('vk', 0))
                            if 1 <= vk <= 255:
                                if km.get('down'):
                                    client.held_vks.add(vk)
                                else:
                                    client.held_vks.discard(vk)
                        except Exception:
                            pass
                    if not start_task.done():
                        await start_task
                    await self.send_engine_command(line_bytes)
        finally:
            if client.held_vks and self.engine_state == 'running':
                for vk in list(client.held_vks):
                    await self.send_engine_command(
                        (json.dumps({'t': 'key', 'vk': vk, 'down': False}, separators=(',', ':')) + '\n').encode('utf-8')
                    )
                client.held_vks.clear()
            self.clients.discard(client)
            await client.close()
            LOG.info('Client WebSocket déconnecté : %s (restants=%d)', peer, len(self.clients))
            if not self.clients:
                self._schedule_idle_shutdown()


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    default_port = int(os.environ.get('UNIVERS_WEB_PORT', '8765'))
    p = argparse.ArgumentParser(description='Pont Web basse latence pour UniversPC.exe')
    p.add_argument('--host', default='127.0.0.1', help='Adresse d’écoute locale (défaut: 127.0.0.1)')
    p.add_argument('--port', type=int, default=default_port, help='Port HTTP/WS local (défaut: 8765)')
    p.add_argument('--engine-port', type=int, default=0, help='Port TCP fixe du moteur (0 = libre auto)')
    p.add_argument('--engine-exe', default=None, help='Chemin vers UniversPC.exe')
    p.add_argument('--engine-cwd', default=None, help='Répertoire de travail du moteur')
    p.add_argument('--engine-cmd', default=None, help='Commande personnalisée avec {port} (tests CPU)')
    p.add_argument('--pause-file', default=None, help='Chemin de pause_carte.txt')
    p.add_argument('--idle-timeout', type=float, default=30.0, help='Délai d’arrêt moteur sans client (s)')
    p.add_argument('--vram-wait-timeout', type=float, default=75.0, help='Attente max libération VRAM (s)')
    p.add_argument('--min-free-vram-mb', type=float, default=3072.0, help='VRAM libre minimale (MiB)')
    p.add_argument('--skip-vram-check', action='store_true', help='Ignore la vérification nvidia-smi (mode CPU/test)')
    p.add_argument('--log-level', default='INFO', help='Niveau de journalisation (DEBUG, INFO, WARNING)')
    p.add_argument('--log-file', default=None, help='Fichier journal facultatif (mode détaché)')
    return p.parse_args(argv)


async def _run_server(args: argparse.Namespace) -> None:
    bridge = UniversBridge(
        host=args.host,
        port=args.port,
        engine_port=args.engine_port,
        engine_exe=args.engine_exe,
        engine_cwd=args.engine_cwd,
        engine_cmd=args.engine_cmd,
        pause_file=args.pause_file,
        idle_timeout=args.idle_timeout,
        vram_wait_timeout=args.vram_wait_timeout,
        min_free_vram_mb=args.min_free_vram_mb,
        skip_vram_check=args.skip_vram_check,
    )
    await bridge.start()

    stop_event = asyncio.Event()
    loop = asyncio.get_running_loop()
    for sig_name in ('SIGINT', 'SIGTERM'):
        sig = getattr(signal, sig_name, None)
        if sig is not None:
            try:
                loop.add_signal_handler(sig, stop_event.set)
            except NotImplementedError:
                signal.signal(sig, lambda *_: loop.call_soon_threadsafe(stop_event.set))

    try:
        await stop_event.wait()
    finally:
        LOG.info('Arrêt du pont Web Univers…')
        await bridge.close()


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    handlers: list[logging.Handler] = [logging.StreamHandler()]
    if args.log_file:
        pathlib.Path(args.log_file).parent.mkdir(parents=True, exist_ok=True)
        handlers.append(logging.FileHandler(args.log_file, encoding='utf-8'))
    logging.basicConfig(
        level=getattr(logging, str(args.log_level).upper(), logging.INFO),
        format='%(asctime)s [%(levelname)s] %(message)s',
        datefmt='%Y-%m-%d %H:%M:%S',
        handlers=handlers,
    )
    try:
        asyncio.run(_run_server(args))
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
