"""Verify a signed K4-DXCluster installer in memory before reading its app files."""
import ctypes as ct
import io
import os
import re
import zipfile
import zlib
import hashlib

VERSION = 'v1.1.0'
PUBLIC_KEY = bytes.fromhex('4c0834b581d96cc4900066359b7c261690ae785d966e3a979d02f77f8f4d89d2')
MAX_ZIP = 8 * 1024 * 1024
MAX_PROGRAM = 16 * 1024 * 1024

# The ordinary ZIP ends with an EOCD record and a fixed 192-byte comment.
# Sign DOMAIN + every byte through the padded version, including the final
# comment length field. Only the last 128 lowercase hex characters are omitted.
DOMAIN = b"K4-DXCluster front USB update v1\0"
PREFIX = b"K4-DXCluster Ed25519 v1 "
HEADER = 64
HEX = 128
COMMENT = HEADER + HEX
EOCD = b"PK\x05\x06"
BAD = "Unsigned or damaged update. Use the original K4-DXCluster installer ZIP."
INCOMPATIBLE = "Incompatible K4-DXCluster update. Use the boot USB installer."
UNAVAILABLE = "This K4 cannot verify updates. Use the boot USB installer."


def _order(version):
    match = re.fullmatch(r"v([0-9]{1,6})\.([0-9]{1,6})\.([0-9]{1,6})(-beta)?", version)
    if not match or any(str(int(n)) != n for n in match.groups()[:3]):
        raise RuntimeError(INCOMPATIBLE)
    return tuple(map(int, match.groups()[:3])) + (match[4] is None,)


def _header(version):
    _order(version)
    return (PREFIX + version.encode("ascii")).ljust(HEADER, b" ")


def prepare(archive, version=VERSION):
    """Convert a comment-free installer to the exact bytes awaiting signature."""
    if (len(archive) + COMMENT > MAX_ZIP or archive[-22:-18] != EOCD
            or archive[-2:] != b"\0\0"):
        raise RuntimeError(BAD)
    return archive[:-2] + COMMENT.to_bytes(2, "little") + _header(version)


def _crypto():
    # Use the OpenSSL already loaded by the system Python. The K4 does not
    # need the openssl command-line tools, pip or an internet connection.
    for module in ("_hashlib", "_ssl"):
        try:
            path = __import__(module).__file__
            if os.name == "nt":  # Local developer builds with CPython 3.
                path = os.path.join(os.path.dirname(path), "libcrypto-3.dll")
            lib = ct.CDLL(path)
            lib.EVP_PKEY_new_raw_public_key
            return lib
        except (ImportError, AttributeError, OSError):
            continue
    raise RuntimeError(UNAVAILABLE)


def _authenticate(message, signature):
    if len(PUBLIC_KEY) != 32 or not any(PUBLIC_KEY):
        raise RuntimeError(UNAVAILABLE)
    lib = _crypto()
    ptr, buf, size, integer = ct.c_void_p, ct.c_char_p, ct.c_size_t, ct.c_int

    def bind(name, result, *args):
        func = getattr(lib, name)
        func.argtypes = args
        func.restype = result
        return func

    try:
        nid = bind("OBJ_sn2nid", integer, buf)(b"ED25519")
        new_key = bind("EVP_PKEY_new_raw_public_key", ptr, integer, ptr, buf, size)
        free_key = bind("EVP_PKEY_free", None, ptr)
        new_ctx = bind("EVP_MD_CTX_new", ptr)
        free_ctx = bind("EVP_MD_CTX_free", None, ptr)
        init = bind("EVP_DigestVerifyInit", integer, ptr, ptr, ptr, ptr, ptr)
        verify = bind("EVP_DigestVerify", integer, ptr, buf, size, buf, size)
    except AttributeError as error:
        raise RuntimeError(UNAVAILABLE) from error
    key = new_key(nid, None, PUBLIC_KEY, len(PUBLIC_KEY)) if nid else None
    if not key:
        raise RuntimeError(UNAVAILABLE)
    ctx = new_ctx()
    try:
        if not ctx or init(ctx, None, None, None, key) != 1:
            raise RuntimeError(UNAVAILABLE)
        if verify(ctx, signature, len(signature), message, len(message)) != 1:
            raise RuntimeError(BAD)
    finally:
        free_ctx(ctx)
        free_key(key)


def verify(data, current=VERSION, expected=None):
    """Return the authenticated new version and plugin, or an operator-facing error."""
    if not isinstance(data, bytes) or not 22 + COMMENT <= len(data) <= MAX_ZIP:
        raise RuntimeError(BAD)
    end = data[-22 - COMMENT:]
    if (end[:4] != EOCD or int.from_bytes(end[20:22], "little") != COMMENT
            or not re.fullmatch(rb"[0-9a-f]{128}", end[-HEX:])):
        raise RuntimeError(BAD)
    _authenticate(DOMAIN + data[:-HEX], bytes.fromhex(end[-HEX:].decode("ascii")))
    try:
        header = end[22:-HEX]
        version = header[len(PREFIX):].rstrip(b" ").decode("ascii")
        if header != _header(version):
            raise RuntimeError(INCOMPATIBLE)
        if version == current:
            raise RuntimeError("K4-DXCluster " + version + " is already installed.")
        if _order(version) < _order(current):
            raise RuntimeError("K4-DXCluster " + version + " is older than the installed version.")
        prefix = "K4-DXCluster/"
        plugin = "libk4dxcluster.so"
        host = "libk4fnrow.so"
        assets = {"cty.dat_copyright.txt", "dxusb.py", "usb_media.py",
                  "k4-dxcluster-usb.socket", "k4-dxcluster-usb@.service"}
        required = assets | {plugin, host, "SHA256SUMS", "offline.py", "registration.py",
                             "Install-K4-DXCluster", "target_partitions.py", "USB.txt"}
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            if len(z.infolist()) != len(required) or set(z.namelist()) != {prefix+n for n in required}:
                raise RuntimeError(INCOMPATIBLE)
            if sum(i.file_size for i in z.infolist()) > MAX_PROGRAM:
                raise RuntimeError(INCOMPATIBLE)
            files = {n:z.read(prefix+n) for n in required}
        sums = files.pop("SHA256SUMS").decode("ascii").splitlines()
        hashes = {n:hashlib.sha256(b).hexdigest() for n,b in files.items()}
        if len(sums) != len(files) or set(sums) != {h+"  "+n for n,h in hashes.items()}:
            raise RuntimeError(BAD)
        # Only the LCD plugin is hot-swappable. Never run USB code or change shared apps.
        if expected is not None and any(hashes[n] != expected[n] for n in assets | {host}):
            raise RuntimeError(INCOMPATIBLE)
        payload = files[plugin]
        if (not payload.startswith(b"\x7fELF\x02\x01")
                or b"\nVERSION = " + repr(version).encode("ascii") + b"\n" not in payload
                or b"\nPUBLIC_KEY = bytes.fromhex('" + PUBLIC_KEY.hex().encode("ascii") + b"')\n" not in payload):
            raise RuntimeError(INCOMPATIBLE)
        return version, payload
    except (ValueError, KeyError, zipfile.BadZipFile, zlib.error) as error:
        raise RuntimeError(BAD) from error
