"""Verify and install Comunidad Obesa updates from GitHub Releases."""
import base64
from contextlib import contextmanager
import ctypes
import hashlib
import hmac
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import urllib.request
import zipfile

REPOSITORY = 'KarimRayhan/comunidad-obesa'
ROOT = Path(__file__).resolve().parent
WORK = ROOT / '.community-update'
STATE = ROOT / 'community-version.txt'
LAUNCHER = 'ComunidadObesa-Red.exe'
RUNTIME = 'moteur/gow3_pc/out/community-runtime/Uncharted.exe'
FILES = {LAUNCHER, 'community-play.cmd', 'community-start.cmd', 'moteur/tools/probe_uncharted.py', RUNTIME}
MAX_DOWNLOAD = 32 * 1024 * 1024


def verified_manifest(body, signature, key):
    modulus = int.from_bytes(base64.b64decode(key['modulus']), 'big')
    exponent = int.from_bytes(base64.b64decode(key['exponent']), 'big')
    width = (modulus.bit_length() + 7) // 8
    value = int.from_bytes(signature, 'big')
    if width < 256 or len(signature) != width or not 0 < value < modulus:
        raise ValueError('Firma inválida')
    digest_info = bytes.fromhex('3031300d060960864801650304020105000420') + hashlib.sha256(body).digest()
    expected = b'\x00\x01' + b'\xff' * (width - len(digest_info) - 3) + b'\x00' + digest_info
    signed = pow(value, exponent, modulus).to_bytes(width, 'big')
    if not hmac.compare_digest(signed, expected):
        raise ValueError('Firma inválida')
    release = json.loads(body)
    if (release['repository'] != REPOSITORY or type(release['version']) is not int or release['version'] < 1
            or not re.fullmatch(r'[0-9a-f]{64}', release['sha256'])
            or not 0 < release['bytes'] <= MAX_DOWNLOAD):
        raise ValueError('Manifiesto inválido')
    return release


def current_version():
    return int(STATE.read_text(encoding='ascii').strip()) if STATE.exists() else 0


def fetch(url, limit):
    request = urllib.request.Request(url, headers={'User-Agent': 'Comunidad-Obesa-Updater/1'})
    with urllib.request.urlopen(request, timeout=5) as stream:
        if not stream.url.startswith('https://'):
            raise ValueError('La descarga requiere HTTPS')
        payload = stream.read(limit + 1)
    if len(payload) > limit:
        raise ValueError('La descarga excede el tamaño permitido')
    return payload


def release_files(bundle, release):
    if len(bundle) != release['bytes'] or not hmac.compare_digest(
            hashlib.sha256(bundle).hexdigest(), release['sha256']):
        raise ValueError('El paquete no coincide con el manifiesto firmado')
    with zipfile.ZipFile(io.BytesIO(bundle)) as package:
        names = package.namelist()
        if set(names) != FILES or len(names) != len(FILES):
            raise ValueError('Archivos inesperados en el paquete')
        if sum(item.file_size for item in package.infolist()) > 64 * 1024 * 1024:
            raise ValueError('El paquete expandido supera el límite')
        return {entry: package.read(entry) for entry in names}


def load_manifest(body, signature):
    key = json.loads((ROOT / 'community-update-public.json').read_bytes())
    return verified_manifest(body, signature, key)


@contextmanager
def update_lock():
    import msvcrt

    WORK.mkdir(exist_ok=True)
    with (WORK / 'lock').open('a+b') as lock:
        lock.seek(0)
        msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        yield


def stage():
    try:
        waiting = load_manifest((WORK/'manifest.json').read_bytes(), (WORK/'manifest.sig').read_bytes())
        if waiting['version'] > current_version():
            release_files((WORK/'bundle.zip').read_bytes(), waiting)
            return 42
    except (OSError, ValueError, KeyError, zipfile.BadZipFile):
        pass
    url = f'https://github.com/{REPOSITORY}/releases/latest/download'
    body = fetch(url + '/community-update.json', 8192)
    signature = fetch(url + '/community-update.sig', 1024)
    release = load_manifest(body, signature)
    if release['version'] <= current_version():
        return 0
    bundle = fetch(url + '/community-update.zip', release['bytes'])
    release_files(bundle, release)
    for name, data in (('bundle.zip', bundle), ('manifest.sig', signature), ('manifest.json', body)):
        (WORK / (name + '.tmp')).write_bytes(data)
        (WORK / (name + '.tmp')).replace(WORK / name)
    return 42


def apply_files(bundle, release):
    files = release_files(bundle, release)
    files['community-version.txt'] = f"{release['version']}\n".encode('ascii')
    targets = {}
    for name in files:
        path = ROOT / name
        if name == RUNTIME:
            path = path.with_name('Uncharted.pending.exe')
        if not path.resolve().is_relative_to(ROOT) or not path.parent.is_dir():
            raise ValueError('Ruta de actualización inválida')
        targets[name] = path
    applied = []
    with TemporaryDirectory(dir=ROOT, prefix='.update-') as temp:
        staging = Path(temp)
        try:
            for index, (name, data) in enumerate(files.items()):
                path = targets[name]
                fresh = staging / str(index)
                fresh.write_bytes(data)
                backup = staging / f'{index}.backup'
                if path.exists():
                    shutil.copy2(path, backup)
                fresh.replace(path)
                applied.append((path, backup))
        except OSError:
            for path, backup in reversed(applied):
                if backup.exists():
                    backup.replace(path)
                else:
                    path.unlink(missing_ok=True)
            raise


def install_after_launcher(parent):
    windows = ctypes.WinDLL('kernel32', use_last_error=True)
    windows.OpenProcess.argtypes = (ctypes.c_ulong, ctypes.c_int, ctypes.c_ulong)
    windows.OpenProcess.restype = ctypes.c_void_p
    windows.WaitForSingleObject.argtypes = (ctypes.c_void_p, ctypes.c_ulong)
    windows.CloseHandle.argtypes = (ctypes.c_void_p,)
    handle = windows.OpenProcess(0x00100000, False, parent)
    if handle:
        try:
            if windows.WaitForSingleObject(handle, 30000) != 0:
                return 1
        finally:
            windows.CloseHandle(handle)
    try:
        with update_lock():
            release = load_manifest((WORK/'manifest.json').read_bytes(), (WORK/'manifest.sig').read_bytes())
            if release['version'] > current_version():
                apply_files((WORK/'bundle.zip').read_bytes(), release)
    finally:
        subprocess.Popen([str(ROOT/LAUNCHER), '--community-no-update'], cwd=ROOT)
    return 0


if __name__ == '__main__':
    try:
        if sys.argv[1:2] == ['--apply']:
            code = install_after_launcher(int(sys.argv[2]))
        else:
            with update_lock():
                code = stage()
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        try:
            (ROOT/'community-update.log').write_text(str(error) + '\n', encoding='utf-8')
        except OSError:
            pass
        code = 1
    sys.exit(code)
