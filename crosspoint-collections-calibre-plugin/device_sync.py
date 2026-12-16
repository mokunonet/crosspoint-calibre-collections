#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
Direct device transport for CrossPoint Collections Exporter (v1.2.1).
Integrates seamlessly with the official CrossPoint Reader wireless Calibre plugin
(CrossPointDevice HTTP + WebSocket protocol + 6-port UDP LAN discovery) as well as
USB / SD mounted devices, and verifies the written file directly on the X4/X3 SD card.
"""

import base64
import json
import os
import select
import socket
import struct
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

from calibre.utils.config import JSONConfig

CROSSPOINT_UDP_PORTS = (8134, 54982, 48123, 39001, 44044, 59678)


class CrossPointSyncError(RuntimeError):
    pass


def normalize_remote_output_path(relative_output_path):
    clean = str(relative_output_path or '.crosspoint/collections.tsv').replace('\\', '/').strip()
    while '//' in clean:
        clean = clean.replace('//', '/')
    if not clean.startswith('/'):
        clean = '/' + clean
    if clean == '/' or clean.endswith('/'):
        clean = clean.rstrip('/') + '/collections.tsv'
    remote_dir, filename = clean.rsplit('/', 1)
    if not remote_dir:
        remote_dir = '/'
    # Guard against accidental /.crosspoint/.crosspoint/collections.tsv configuration
    if remote_dir.lower() == '/.crosspoint/.crosspoint':
        remote_dir = '/.crosspoint'
        clean = f'/.crosspoint/{filename}'
    return clean, remote_dir, filename


def _resolve_cp_ws_module(connected_device=None):
    """
    Locates the official CrossPoint Reader plugin's ws_client module if loaded.
    Note: The official crosspoint_reader zip omits plugin-import-name-*.txt, so we
    also introspect connected_device.__class__.__module__ inside sys.modules.
    """
    if connected_device is not None:
        try:
            mod_name = getattr(connected_device.__class__, '__module__', '') or ''
            if '.' in mod_name:
                pkg = mod_name.rsplit('.', 1)[0]
                cand = sys.modules.get(pkg + '.ws_client')
                if cand is not None and hasattr(cand, 'upload_file'):
                    return cand
            drv_mod = sys.modules.get(mod_name)
            cand = getattr(drv_mod, 'ws_client', None) if drv_mod is not None else None
            if cand is not None and hasattr(cand, 'upload_file'):
                return cand
        except Exception:
            pass
    try:
        from calibre_plugins.crosspoint_reader import ws_client as cp_ws
        return cp_ws
    except Exception:
        return None


def _broadcast_from_ip(ip_str):
    parts = str(ip_str or '').split('.')
    if len(parts) != 4:
        return None
    try:
        for p in parts:
            val = int(p)
            if val < 0 or val > 255:
                return None
    except Exception:
        return None
    parts[-1] = '255'
    return '.'.join(parts)


def _local_subnet_broadcasts():
    bcasts = set()
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            ip = info[4][0]
            if not ip.startswith('127.'):
                b = _broadcast_from_ip(ip)
                if b:
                    bcasts.add(b)
    except Exception:
        pass
    # Also probe default outbound interface IP (reliable on macOS/Linux/Windows)
    for probe_target in (('10.255.255.255', 1), ('192.168.1.1', 1)):
        s = None
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.connect(probe_target)
            ip = s.getsockname()[0]
            if ip and not ip.startswith('127.'):
                b = _broadcast_from_ip(ip)
                if b:
                    bcasts.add(b)
        except Exception:
            pass
        finally:
            if s is not None:
                try:
                    s.close()
                except Exception:
                    pass
    return bcasts


def discover_crosspoint_udp(timeout=1.2, extra_hosts=None):
    """
    Built-in implementation of CrossPoint's 6-port UDP LAN discovery protocol
    (sends b'hello' -> receives 'crosspoint;<ws_port>'), so home Wi-Fi STA IPs
    are discovered reliably even when CrossPoint Reader's ws_client isn't importable.
    """
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        sock.settimeout(0.35)
        try:
            sock.bind(('', 0))
        except Exception:
            pass

        targets = []
        for bcast in _local_subnet_broadcasts():
            for port in CROSSPOINT_UDP_PORTS:
                targets.append((bcast, port))
        for port in CROSSPOINT_UDP_PORTS:
            targets.append(('255.255.255.255', port))
        for extra in (extra_hosts or ()):
            if not extra:
                continue
            for port in CROSSPOINT_UDP_PORTS:
                targets.append((extra, port))
            bcast = _broadcast_from_ip(extra)
            if bcast:
                for port in CROSSPOINT_UDP_PORTS:
                    targets.append((bcast, port))

        for _ in range(2):
            for dst_host, dst_port in targets:
                try:
                    sock.sendto(b'hello', (dst_host, dst_port))
                except Exception:
                    pass
            deadline = time.time() + timeout
            while time.time() < deadline:
                try:
                    data, addr = sock.recvfrom(256)
                except Exception:
                    break
                text = data.decode('utf-8', 'ignore').strip()
                if not text.startswith('crosspoint'):
                    continue
                ws_port = 81
                semi = text.find(';')
                if semi != -1:
                    try:
                        ws_port = int(text[semi + 1:].strip().split(',')[0])
                    except Exception:
                        ws_port = 81
                return addr[0], ws_port
    finally:
        try:
            sock.close()
        except Exception:
            pass
    return None, None


def resolve_wireless_connection_params(connected_device=None):
    """
    Reads live (host, port, chunk_size, retries, retry_delay, timeout) from the
    connected CrossPointDevice instance, built-in 6-port UDP LAN discovery,
    crosspoint.local mDNS, or configured IP fallback.
    """
    cp_prefs = JSONConfig('plugins/crosspoint_reader')
    cfg_host = str(cp_prefs.get('host') or '192.168.4.1').strip()
    cfg_port = int(cp_prefs.get('port') or 81)
    chunk_size = min(int(cp_prefs.get('chunk_size') or 2048), 2048)
    if chunk_size <= 0:
        chunk_size = 2048
    retries = max(1, int(cp_prefs.get('upload_retries') or 3) + 1)
    retry_delay = max(0, int(cp_prefs.get('retry_delay') or 2))
    timeout = max(10, int(cp_prefs.get('socket_timeout') or 20))

    host = None
    port = None
    model = None
    cp_ws = _resolve_cp_ws_module(connected_device)

    if connected_device is not None:
        cand_host = getattr(connected_device, 'device_host', None)
        if cand_host and _probe_crosspoint_http(cand_host, timeout=2.5):
            host = cand_host
            port = getattr(connected_device, 'device_port', None) or cfg_port
            model = getattr(connected_device, 'device_model', None)

    if not host and cp_ws is not None and hasattr(cp_ws, 'discover_device'):
        try:
            disc_host, disc_port = cp_ws.discover_device(timeout=1.2, extra_hosts=[cfg_host])
            if disc_host:
                host = disc_host
                port = disc_port or cfg_port
        except Exception:
            pass

    if not host:
        disc_host, disc_port = discover_crosspoint_udp(timeout=1.2, extra_hosts=[cfg_host])
        if disc_host:
            host = disc_host
            port = disc_port or cfg_port

    if not host:
        for probe_candidate in (cfg_host, 'crosspoint.local', '192.168.4.1'):
            if probe_candidate and _probe_crosspoint_http(probe_candidate, timeout=2.0):
                host = probe_candidate
                port = cfg_port
                break

    if not host:
        return None

    return {
        'host': host,
        'port': int(port or cfg_port),
        'chunk_size': chunk_size,
        'max_attempts': retries,
        'retry_delay': retry_delay,
        'timeout': timeout,
        'model': model or _fetch_device_model(host),
    }


def _probe_crosspoint_http(host, timeout=2.5):
    url = f'http://{host}/api/status'
    try:
        with urllib.request.urlopen(url, timeout=timeout) as resp:
            raw = resp.read().decode('utf-8', 'ignore')
            data = json.loads(raw)
            return isinstance(data, dict)
    except Exception:
        return False


def _fetch_device_model(host):
    url = f'http://{host}/api/status'
    try:
        with urllib.request.urlopen(url, timeout=3.0) as resp:
            data = json.loads(resp.read().decode('utf-8', 'ignore'))
            return data.get('device') or 'CrossPoint Reader'
    except Exception:
        return 'CrossPoint Reader'


def fetch_remote_book_lpaths(host, base_path='/', timeout=4.0, max_depth=4):
    """
    Lightweight recursive scan of CrossPoint's HTTP /api/files endpoint, used
    as a fallback if wireless sync is triggered before Calibre finishes
    populating device_view.
    """
    supported_exts = {'.epub', '.xtc', '.xtch', '.txt', '.md'}
    found = []

    def _walk(cur_dir, depth):
        if depth > max_depth:
            return
        q = urllib.parse.urlencode({'path': cur_dir})
        try:
            with urllib.request.urlopen(f'http://{host}/api/files?{q}', timeout=timeout) as resp:
                entries = json.loads(resp.read().decode('utf-8', 'ignore'))
        except Exception:
            return
        if not isinstance(entries, list):
            return
        for entry in entries:
            name = str(entry.get('name') or '').strip()
            if not name or name.startswith('.'):
                continue
            full = ('/' + name) if cur_dir == '/' else (cur_dir.rstrip('/') + '/' + name)
            if entry.get('isDirectory'):
                _walk(full, depth + 1)
            elif entry.get('isEpub') or os.path.splitext(name)[1].lower() in supported_exts:
                found.append(full)

    _walk(base_path or '/', 0)
    return found


def _ensure_non_dot_dirs_on_device(host, remote_dir, timeout=8):
    if not remote_dir or remote_dir == '/':
        return
    segments = [seg for seg in remote_dir.split('/') if seg]
    current = '/'
    for seg in segments:
        if seg.startswith('.'):
            current = ('/' + seg) if current == '/' else (current + '/' + seg)
            continue
        exists = False
        try:
            q = urllib.parse.urlencode({'path': current})
            with urllib.request.urlopen(f'http://{host}/api/files?{q}', timeout=timeout) as resp:
                entries = json.loads(resp.read().decode('utf-8', 'ignore'))
                for entry in entries:
                    if entry.get('isDirectory') and entry.get('name') == seg:
                        exists = True
                        break
        except Exception:
            pass

        if not exists:
            body = urllib.parse.urlencode({'name': seg, 'path': current}).encode('utf-8')
            req = urllib.request.Request(
                f'http://{host}/mkdir',
                data=body,
                method='POST',
                headers={'Content-Type': 'application/x-www-form-urlencoded'},
            )
            try:
                with urllib.request.urlopen(req, timeout=timeout) as resp:
                    resp.read()
            except urllib.error.HTTPError as exc:
                if exc.code != 400:
                    raise CrossPointSyncError(f'Could not create folder {seg} in {current}: HTTP {exc.code}')
        current = ('/' + seg) if current == '/' else (current + '/' + seg)


def _upload_via_http_multipart(host, remote_dir, filename, payload_bytes, timeout=15):
    """
    Uploads atomically via CrossPointWebServer's POST /upload?path=<dir>&overwrite=1
    handler (which stages <dest>.part and calls Storage.replaceFile on the ESP32-C3).
    """
    boundary = '----CrossPointCollections' + base64.b16encode(os.urandom(8)).decode('ascii')
    header_part = (
        f'--{boundary}\r\n'
        f'Content-Disposition: form-data; name="file"; filename="{filename}"\r\n'
        f'Content-Type: application/octet-stream\r\n\r\n'
    ).encode('utf-8')
    footer_part = f'\r\n--{boundary}--\r\n'.encode('utf-8')
    body = header_part + payload_bytes + footer_part

    query = urllib.parse.urlencode({'path': remote_dir, 'overwrite': '1'})
    url = f'http://{host}/upload?{query}'
    req = urllib.request.Request(
        url,
        data=body,
        method='POST',
        headers={
            'Content-Type': f'multipart/form-data; boundary={boundary}',
            'Content-Length': str(len(body)),
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            resp_text = resp.read().decode('utf-8', 'ignore')
            if resp.status != 200:
                raise CrossPointSyncError(f'HTTP upload returned {resp.status}: {resp_text}')
    except urllib.error.HTTPError as exc:
        err_body = ''
        try:
            err_body = exc.read().decode('utf-8', 'ignore')
        except Exception:
            pass
        raise CrossPointSyncError(f'HTTP /upload failed ({exc.code}): {err_body or exc.reason}')


def _verify_remote_file_on_sd(host, full_remote_path, expected_size, timeout=10):
    """
    Reads back full_remote_path from CrossPointWebServer's GET /download?path=...
    endpoint to confirm Storage.exists(full_remote_path) == true on the X4/X3 SD card.
    Always drains the entire response body because CrossPoint's HTTP server is single-threaded.
    """
    query = urllib.parse.urlencode({'path': full_remote_path})
    url = f'http://{host}/download?{query}'
    try:
        with urllib.request.urlopen(url, timeout=timeout) as resp:
            data = resp.read()
            if resp.status != 200:
                raise CrossPointSyncError(
                    f'SD verification failed for {full_remote_path}: HTTP {resp.status}'
                )
            if len(data) != expected_size:
                raise CrossPointSyncError(
                    f'SD size mismatch for {full_remote_path}: wrote {expected_size} B, read back {len(data)} B'
                )
            return len(data)
    except urllib.error.HTTPError as exc:
        err_body = ''
        try:
            err_body = exc.read().decode('utf-8', 'ignore')
        except Exception:
            pass
        raise CrossPointSyncError(
            f'SD card verification failed ({exc.code} on {full_remote_path}): {err_body or exc.reason}'
        )


def _delete_existing_remote_file(host, full_remote_path, timeout=8):
    body = urllib.parse.urlencode({'paths': json.dumps([full_remote_path])}).encode('utf-8')
    req = urllib.request.Request(
        f'http://{host}/delete',
        data=body,
        method='POST',
        headers={'Content-Type': 'application/x-www-form-urlencoded'},
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            resp.read()
    except urllib.error.HTTPError as exc:
        err_text = ''
        try:
            err_text = exc.read().decode('utf-8', 'ignore')
        except Exception:
            pass
        if 'protected' in err_text.lower():
            raise CrossPointSyncError(f'CrossPoint refused to replace {full_remote_path}: {err_text}')
    except Exception:
        pass


def _fallback_ws_upload_bytes(host, port, remote_dir, filename, payload_bytes, chunk_size=2048, timeout=15):
    """
    Self-contained RFC 6455 WebSocket uploader speaking CrossPointWebServer's
    START:<filename>:<size>:<path> -> READY -> binary chunks -> DONE protocol.
    """
    sock = socket.create_connection((host, port), timeout=timeout)
    sock.settimeout(timeout)
    try:
        key = base64.b64encode(os.urandom(16)).decode('ascii')
        handshake = (
            f'GET / HTTP/1.1\r\n'
            f'Host: {host}:{port}\r\n'
            f'Upgrade: websocket\r\n'
            f'Connection: Upgrade\r\n'
            f'Sec-WebSocket-Key: {key}\r\n'
            f'Sec-WebSocket-Version: 13\r\n\r\n'
        )
        sock.sendall(handshake.encode('ascii'))

        buf = b''
        while b'\r\n\r\n' not in buf:
            chunk = sock.recv(1024)
            if not chunk:
                raise CrossPointSyncError('WebSocket handshake closed unexpectedly')
            buf += chunk
        status_line = buf.split(b'\r\n', 1)[0].decode('latin1', 'ignore')
        if '101' not in status_line:
            raise CrossPointSyncError(f'WebSocket handshake failed: {status_line}')

        leftover = bytearray(buf.split(b'\r\n\r\n', 1)[1])

        def recv_exact(n):
            while len(leftover) < n:
                more = sock.recv(max(1024, n - len(leftover)))
                if not more:
                    raise CrossPointSyncError('Socket closed during WebSocket frame read')
                leftover.extend(more)
            out = bytes(leftover[:n])
            del leftover[:n]
            return out

        def send_frame(opcode, data_bytes):
            first = 0x80 | (opcode & 0x0F)
            length = len(data_bytes)
            hdr = bytearray([first])
            if length <= 125:
                hdr.append(0x80 | length)
            elif length <= 65535:
                hdr.append(0x80 | 126)
                hdr.extend(struct.pack('!H', length))
            else:
                hdr.append(0x80 | 127)
                hdr.extend(struct.pack('!Q', length))
            mask = os.urandom(4)
            hdr.extend(mask)
            masked = bytearray(data_bytes)
            for idx in range(length):
                masked[idx] ^= mask[idx % 4]
            sock.sendall(hdr + masked)

        def read_text_msg():
            deadline = time.time() + timeout
            while time.time() < deadline:
                b1, b2 = recv_exact(2)
                opcode = b1 & 0x0F
                is_masked = (b2 & 0x80) != 0
                length = b2 & 0x7F
                if length == 126:
                    length = struct.unpack('!H', recv_exact(2))[0]
                elif length == 127:
                    length = struct.unpack('!Q', recv_exact(8))[0]
                mask = recv_exact(4) if is_masked else b''
                body = recv_exact(length) if length else b''
                if is_masked:
                    body = bytes(b ^ mask[i % 4] for i, b in enumerate(body))
                if opcode == 0x8:
                    raise CrossPointSyncError('CrossPoint closed WebSocket connection')
                if opcode == 0x9:
                    send_frame(0xA, body)
                    continue
                if opcode == 0x1:
                    return body.decode('utf-8', 'ignore')
            raise CrossPointSyncError('Timed out waiting for CrossPoint WebSocket response')

        size = len(payload_bytes)
        send_frame(0x1, f'START:{filename}:{size}:{remote_dir}'.encode('utf-8'))
        reply = read_text_msg()
        if reply != 'READY':
            raise CrossPointSyncError(f'CrossPoint rejected upload START: {reply}')

        offset = 0
        while offset < size:
            piece = payload_bytes[offset:offset + chunk_size]
            send_frame(0x2, piece)
            offset += len(piece)
            while leftover or select.select([sock], [], [], 0)[0]:
                msg = read_text_msg()
                if msg == 'DONE':
                    return
                if msg.startswith('ERROR'):
                    raise CrossPointSyncError(msg)

        while True:
            msg = read_text_msg()
            if msg == 'DONE':
                return
            if msg.startswith('ERROR'):
                raise CrossPointSyncError(msg)
    finally:
        try:
            sock.close()
        except Exception:
            pass


def upload_collections_wireless(params, relative_output_path, content, progress_cb=None):
    """
    Uploads collections.tsv / collections.jsonl over Wi-Fi to a CrossPoint X4 / X3
    running File Transfer -> Calibre Wireless (or Wi-Fi File Transfer) and verifies
    via GET /download that Storage.exists(full_remote_path) succeeds on the SD card.
    """
    host = params['host']
    port = params['port']
    chunk_size = params['chunk_size']
    max_attempts = params['max_attempts']
    retry_delay = params['retry_delay']
    timeout = params['timeout']

    full_remote_path, remote_dir, filename = normalize_remote_output_path(relative_output_path)
    payload_bytes = content.encode('utf-8')

    _ensure_non_dot_dirs_on_device(host, remote_dir, timeout=timeout)

    last_err = None
    for attempt in range(1, max_attempts + 1):
        try:
            uploaded = False
            # Primary transport: atomic HTTP POST /upload?path=<remote_dir>&overwrite=1
            try:
                _upload_via_http_multipart(
                    host=host,
                    remote_dir=remote_dir,
                    filename=filename,
                    payload_bytes=payload_bytes,
                    timeout=timeout,
                )
                uploaded = True
            except Exception:
                uploaded = False

            # Fallback transport: WebSocket port 81 (START:<filename>:<size>:<path>)
            if not uploaded:
                _delete_existing_remote_file(host, full_remote_path, timeout=timeout)
                _fallback_ws_upload_bytes(
                    host=host,
                    port=port,
                    remote_dir=remote_dir,
                    filename=filename,
                    payload_bytes=payload_bytes,
                    chunk_size=chunk_size,
                    timeout=timeout,
                )

            # Hardware read-back check: proves Storage.exists(full_remote_path) == true on X4 SD card
            verified_bytes = _verify_remote_file_on_sd(
                host=host,
                full_remote_path=full_remote_path,
                expected_size=len(payload_bytes),
                timeout=timeout,
            )
            if progress_cb:
                progress_cb(1.0)
            return f'{full_remote_path} (verified {verified_bytes} B on SD card)'
        except Exception as exc:
            last_err = exc
            if attempt < max_attempts and retry_delay > 0:
                time.sleep(retry_delay)

    raise CrossPointSyncError(f'Wireless upload to {host}:{port} failed: {last_err}')
