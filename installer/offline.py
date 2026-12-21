"""K4-DXCluster v1. Validate the target before writing. Failures undo the file changes."""
import hashlib
import os
import re
import sys
from contextlib import ExitStack
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from registration import next_fn_entry, require

APP = Path("opt/k4-dxcluster")
ROW = Path("opt/k4-fn-row")
ENTRIES = ROW / "apps.d"
SYSTEM = Path("etc/systemd/system")
DROP = SYSTEM / "ksrv.service.d/90-k4-fn-row.conf"
LIB = APP / "plugins/generic/libk4dxcluster.so"
HOST = ROW / "plugins/generic/libk4fnrow.so"
MARKER = ROW / ".k4-fn-api-v1"
SOCKET = SYSTEM / "k4-dxcluster-usb.socket"
SERVICE = SYSTEM / "k4-dxcluster-usb@.service"
LINK = SYSTEM / "sockets.target.wants" / SOCKET.name
TARGET = "../" + SOCKET.name
HOST_SHA = "fddd6361903d1c4e150076c54a97665e86397881cbb8530c43be33dec54aa5e5"
HOSTS = {HOST_SHA, "107ddea5234c761dc39cef9f3c1d3424254525685f1a16af7f37fd8f88d6db7a"}
FIRMWARE = {
    "usr/sbin/kui": "1ed58870cea82dad845b272b67f3a579cb43d32bf2768617c9627125c441697d",
    "usr/sbin/ksrv": "1b2cad160723e3b26364ce0844bccb9574de1b7cfd32a91270758988200d0152",
}
CONFIG = b"""# K4 custom Fn row API 1
[Service]
Environment="QT_PLUGIN_PATH=/opt/k4-fn-row/plugins"
Environment="QT_QPA_GENERIC_PLUGINS=k4fnrow"
"""
ENTRY = ("/" + str(LIB) + " k4dxcluster\n").encode()
FILES = [LIB, APP/"cty.dat_copyright.txt", APP/"dxusb.py", APP/"usb_media.py", SERVICE, SOCKET]

def digest(data):
    return hashlib.sha256(data).hexdigest()

def trusted(path, directory=False):
    st = path.lstat()
    require(not path.is_symlink() and st.st_uid == os.geteuid() and not st.st_mode & 0o022
            and (path.is_dir() if directory else path.is_file() and st.st_nlink == 1),
            "Unexpected ownership, type or permissions at " + str(path))

def verify_source():
    for line in (HERE/"SHA256SUMS").read_text().splitlines():
        expected, name = line.split("  ")
        require(Path(name).name == name and digest((HERE/name).read_bytes()) == expected,
                "Installer checksum mismatch: " + name)
    require(digest((HERE/HOST.name).read_bytes()) == HOST_SHA, "Unexpected Fn host")

def plan(base, remove=False, live_hashes=None):
    if live_hashes is None:
        verify_source()
    else:
        require(remove, "Live inventory is only for removal")
    for rel in [*map(Path, FIRMWARE), Path("etc/fstab"), HOST, DROP, ENTRIES/"entry", LINK, *FILES]:
        for d in reversed(rel.parents):
            if os.path.lexists(base/d):
                trusted(base/d, True)
    for name, expected in FIRMWARE.items():
        trusted(base/name)
        require(digest((base/name).read_bytes()) == expected, "K4 R40 required")
    trusted(base/"etc/fstab")
    for line in (base/"etc/fstab").read_text().splitlines():
        fields = line.split("#",1)[0].split()
        if len(fields) > 1:
            require(fields[1].split("/")[:2] not in (["","opt"],["","etc"],["","usr"]),
                    "Unsupported split filesystem")
    shared = {}
    if (base/ROW).exists():
        for p in (HOST, MARKER, DROP):
            trusted(base/p)
        trusted(base/ENTRIES, True)
        host = digest((base/HOST).read_bytes())
        require(host in HOSTS and (base/MARKER).read_bytes() == ("api=1\nsha256="+host+"\n").encode()
                and (base/DROP).read_bytes() == CONFIG, "Incompatible shared Fn host")
    else:
        require(live_hashes is None, "Shared Fn host is missing")
        require(not os.path.lexists(base/DROP), "Unexpected Fn configuration")
        for conf in (base/DROP.parent).glob("*.conf"):
            trusted(conf)
            require(b"QT_" not in conf.read_bytes(), "Conflicting Qt startup configuration")
        shared = {HOST:(HERE/HOST.name).read_bytes(), MARKER:("api=1\nsha256="+HOST_SHA+"\n").encode(), DROP:CONFIG}
    installed = (base/APP).exists()
    record = APP/"installation.txt"
    if installed:
        require(not shared, "Missing Fn host")
        trusted(base/record)
        version, name, owner = (base/record).read_text().splitlines()
        require(version == "v1" and re.fullmatch(r"[0-9]{2}-[a-z0-9][a-z0-9-]{0,47}\.app", name)
                and owner in ("shared","created"), "Unknown installation")
        reg = ENTRIES/name
    else:
        require(not remove, "DX Cluster is not installed")
        owner = "created" if shared else "shared"
        reg = ENTRIES/"10-dxcluster.app" if shared else next_fn_entry(base/ENTRIES).relative_to(base)
    items = {p:(None if live_hashes is not None else (HERE/p.name).read_bytes()) for p in FILES}
    items[record] = ("v1\n"+reg.name+"\n"+owner+"\n").encode()
    items[LINK] = TARGET
    items[reg] = ENTRY
    if not installed:
        for p in items:
            require(not os.path.lexists(base/p), "Occupied path: "+str(p))
        return "INSTALL", {**shared, **items}
    for p, data in items.items():
        if p == LINK:
            require((base/p).is_symlink() and os.readlink(base/p)==TARGET, "Unexpected USB socket link")
        else:
            trusted(base/p)
            actual=(base/p).read_bytes()
            if data is None:
                require(digest(actual)==live_hashes[p.name], "Changed file: "+str(p))
            else:
                require(actual==data, "Changed file: "+str(p))
    if not remove:
        return "CURRENT", {}
    allowed = set(items) | {LIB.parent, LIB.parent.parent}
    require(all(p.relative_to(base) in allowed for p in (base/APP).rglob("*")), "Unexpected application files")
    changes = dict.fromkeys(reversed(items))
    known = {HOST,MARKER,HOST.parent,HOST.parent.parent,ENTRIES,reg}
    if owner == "created" and all(p.relative_to(base) in known for p in (base/ROW).rglob("*")):
        changes.update(dict.fromkeys([DROP, MARKER, HOST]))
    return "UNINSTALL", changes

def create(path, data):
    if isinstance(data, str):
        path.symlink_to(data)
        return
    with path.open("xb") as f:
        try:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
            require(path.read_bytes()==data, "File verification failed")
        except BaseException:
            path.unlink()
            raise

def apply(base, changes, check=None):
    with ExitStack() as undo:
        for rel, data in changes.items():
            path = base/rel
            if data is None:
                old = os.readlink(path) if rel==LINK else path.read_bytes()
                path.unlink()
                undo.callback(create,path,old)
            else:
                for d in reversed(rel.parents):
                    if not (base/d).exists():
                        (base/d).mkdir(mode=0o755)
                        undo.callback((base/d).rmdir)
                create(path,data)
                undo.callback(path.unlink)
        if changes.get(LIB,False) is None:
            dirs = [LIB.parent, LIB.parent.parent, APP]
            if HOST in changes:
                dirs.extend([HOST.parent, HOST.parent.parent, ENTRIES, ROW])
            for d in dirs:
                (base/d).rmdir()
                undo.callback((base/d).mkdir,0o755)
        else:
            require(plan(base)==("CURRENT",{}), "Installation verification failed")
        if check:
            check()
        undo.pop_all()

if __name__=="__main__":
    os.umask(0o022)
    try:
        base=Path(sys.argv[1]).resolve()
        require(base!=Path("/") and base.is_mount() and os.geteuid()==0, "Run from SystemRescue")
        require(sys.argv[2] in ("--install","--uninstall"), "Invalid operation")
        action, changes=plan(base,sys.argv[2]=="--uninstall")
        if len(sys.argv)==3:
            print(action)
        else:
            require(action==sys.argv[3] and changes, "Target changed since confirmation")
            apply(base, changes)
            print("Verified K4-DXCluster "+action)
    except (RuntimeError,OSError,ValueError) as error:
        raise SystemExit(str(error))
