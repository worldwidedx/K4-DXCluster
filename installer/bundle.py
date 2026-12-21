"""Build the standalone front LCD maintenance helper."""
import ast
import hashlib
from pathlib import Path

src = Path(__file__).resolve().parent

def bundle(notice):
    files = {p.name:p.read_bytes().replace(b'\r\n',b'\n') for p in
             (src.parent/"dxusb.py",src/"usb_media.py",src/"k4-dxcluster-usb.socket",
              src/"k4-dxcluster-usb@.service")}
    files["cty.dat_copyright.txt"]=notice
    expected={name:hashlib.sha256(data).hexdigest() for name,data in files.items()}
    code=(src/"offline.py").read_text(encoding="utf-8").split('if __name__=="__main__":')[0]
    code=code.replace("sys.path.insert(0, str(HERE))","")
    code=code.replace("from registration import next_fn_entry, require",
                      (src/"registration.py").read_text(encoding="utf-8"))
    code+="\nEXPECTED="+repr(expected)+"\n"
    for name in ("usb_media.py", "update.py", "live_update.py", "remove.py"):
        code+=(src/name).read_text(encoding="utf-8")+"\n"
    ast.parse(code, feature_version=(3,8))
    return code
