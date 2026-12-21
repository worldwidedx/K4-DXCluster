"""Build one signed K4-DXCluster installer for boot and front USB updates.

Increment VERSION in installer/update.py before compiling each new release.
Supply the SHA-256 printed by the passing R40 build and the matching external
Ed25519 private key to --plugin-sha256 and --sign-key. Use OpenSSL 3.
Run test_package.py on Linux to test the resulting .build/front-usb kit.
"""
import argparse
import ast
import hashlib
from pathlib import Path
import subprocess
import tempfile
import zipfile
from installer import update
from installer.bundle import bundle

ROOT = Path(__file__).resolve().parent
FOLDER = "K4-DXCluster/"
BUILD = ROOT/".build"
DST = BUILD/"front-usb"/"K4-DXCluster-Install.zip"
HOST = "libk4fnrow.so"
PLUGIN = "libk4dxcluster.so"
HOST_SHA = "fddd6361903d1c4e150076c54a97665e86397881cbb8530c43be33dec54aa5e5"

def sha(data):
    return hashlib.sha256(data).hexdigest()

def sign(archive, key):
    if ROOT in key.resolve().parents:
        raise ValueError("Keep the publishing key outside the project.")
    public = subprocess.check_output(["openssl","pkey","-in",str(key),"-pubout","-outform","DER"])
    if public[-32:] != update.PUBLIC_KEY:
        raise ValueError("Publisher key does not match the DX Cluster updater")
    body = update.prepare(archive)
    with tempfile.TemporaryDirectory() as tmp:
        message = Path(tmp)/"message"
        message.write_bytes(update.DOMAIN+body)
        signature = subprocess.check_output(["openssl","pkeyutl","-sign","-rawin",
                                             "-inkey",str(key),"-in",str(message)])
    return body + signature.hex().encode("ascii")

def package(key, plugin_sha):
    DST.parent.mkdir(exist_ok=True, parents=True)
    items = {}
    for name, path in [(HOST,BUILD/HOST), (PLUGIN,BUILD/"app"/PLUGIN),
                       ("cty.dat_copyright.txt",BUILD/"app"/"cty.dat_copyright.txt")]:
        items[name] = path.read_bytes()
    for name, expected in [(HOST,HOST_SHA),(PLUGIN,plugin_sha)]:
        if sha(items[name]) != expected:
            raise SystemExit("Unexpected release binary: "+name)
    for name in ("dxusb.py","offline.py","target_partitions.py","registration.py","usb_media.py",
                 "k4-dxcluster-usb.socket","k4-dxcluster-usb@.service","Install-K4-DXCluster","USB.txt"):
        source = ROOT if name=="dxusb.py" else ROOT/"installer"
        data = (source/name).read_bytes().replace(b'\r\n',b'\n')
        if name.endswith(".py"):
            ast.parse(data,feature_version=(3,8))
        items[name] = data
    if bundle(items["cty.dat_copyright.txt"]).encode() not in items[PLUGIN]:
        raise SystemExit("Rebuild the LCD plugin with the current maintenance helper")
    items["SHA256SUMS"] = "".join(f"{sha(data)}  {name}\n" for name,data in items.items()).encode()
    tmp = DST.with_suffix(".zip.tmp")
    with zipfile.ZipFile(tmp,"w") as z:
        for name,data in items.items():
            entry = zipfile.ZipInfo(FOLDER+name,(2026,12,18,0,0,0))
            entry.create_system = 3
            entry.external_attr = (0o100755 if name=="Install-K4-DXCluster" else 0o100644)<<16
            z.writestr(entry,data,compress_type=zipfile.ZIP_DEFLATED)
    signed = sign(tmp.read_bytes(),key)
    version, payload = update.verify(signed, current="v0.0.0")
    if version != update.VERSION or payload != items[PLUGIN]:
        raise SystemExit("Signed plugin verification failed")
    tmp.write_bytes(signed)
    with zipfile.ZipFile(tmp) as z:
        if z.testzip() or any(z.read(FOLDER+k)!=v for k,v in items.items()):
            raise SystemExit("ZIP verification failed")
    tmp.replace(DST)
    line = sha(DST.read_bytes())+"  "+DST.name+"\n"
    DST.with_suffix(".zip.sha256").write_bytes(line.encode())
    print(line,end="")

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--sign-key",required=True,type=Path)
    parser.add_argument("--plugin-sha256",required=True)
    args=parser.parse_args()
    package(args.sign_key,args.plugin_sha256)
