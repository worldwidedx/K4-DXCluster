"""Exercise the exact ZIP against temporary Linux filesystems only."""
import importlib.util
from contextlib import contextmanager
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile
from package import ROOT, DST, sha
from installer.bundle import bundle

def load(path):
    spec=importlib.util.spec_from_file_location(path.stem,path)
    module=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

def fail():
    raise RuntimeError("Simulated failure")

def test_update(base, m, snapshot, scope):
    signed = DST.read_bytes()
    version = scope["VERSION"]
    verify = scope["verify"]
    reject(lambda:verify(signed))
    reject(lambda:verify(signed,"v999999.0.0"))
    reject(lambda:verify(signed[:-192],"v1.0.0"))
    reject(lambda:verify(signed[:42]+bytes([signed[42]^1])+signed[43:],"v1.0.0"))
    reject(lambda:verify(signed,"v1.0.0",{**scope["EXPECTED"],m.HOST.name:"changed"}))
    installed = snapshot()
    path = base/m.LIB
    payload = path.read_bytes()
    path.write_bytes(b"previous version")
    old = snapshot()
    hashes = {**scope["EXPECTED"],m.LIB.name:sha(path.read_bytes())}
    scope["VERSION"] = "v1.0.0"
    with tempfile.TemporaryDirectory() as temp:
        media = Path(temp)
        @contextmanager
        def mounted(*_):
            fd = os.open(media, os.O_DIRECTORY|os.O_RDONLY)
            try:
                yield fd
            finally:
                os.close(fd)
        scope["mounted"]=mounted
        token = "drive A"
        scope["probe"]=lambda:("dev","volume",token)
        check = scope["candidate"]
        reject(check)
        file = media/scope["ZIP_NAME"]
        file.symlink_to(DST)
        reject(check)
        file.unlink()
        file.write_bytes(signed)
        found,ticket,data=check()
        assert found==version and data==payload
        token="drive B"
        reject(lambda:check(ticket))
        token="drive A"
        file.write_bytes(signed[:-1])
        reject(lambda:check(ticket))
        file.write_bytes(signed)
        scope["receiving"]=lambda:False
        def install():
            scope["update_live"](base,hashes,123,b"lcd",lambda:None,ticket)
        reject(install)
        scope["receiving"]=lambda:True
        def failed_restart(*_):
            # The previous library is still staged until LCD startup completes.
            during=snapshot()
            assert installed.items() <= during.items()
            assert [during[k] for k in during.keys()-installed.keys()]==[sha(b"previous version")]
            fail()
        scope["restart_display"]=failed_restart
        reject(install)
        assert snapshot()==old
        scope["restart_display"]=lambda *_:None
        install()
        assert snapshot()==installed
    scope["VERSION"]=version
    print("PASS signed USB update, same/older, missing, tampered, incompatible, media swap, busy, rollback")

def test_live(base, kit, m, snapshot, shared):
    # Run exactly the script embedded in the LCD plugin with simulated services.
    scope={"__name__":"fixture","__file__":str(kit/"fixture.py")}
    exec(bundle((kit/"cty.dat_copyright.txt").read_bytes()),scope)
    if shared:
        test_update(base,m,snapshot,scope)
    hashes=dict(scope["EXPECTED"])
    hashes[m.LIB.name]=sha((base/m.LIB).read_bytes())
    events=[]
    def control(*args):
        events.append(args)
    def remove(idle, refresh):
        scope["remove_live"](base,hashes,control,idle,refresh)
    active=snapshot()
    reject(lambda:remove(lambda:False, lambda _:fail()))
    assert not events and snapshot()==active
    reject(lambda:remove(lambda:True, lambda _:fail()))
    assert snapshot()==active and events[-1]==("start",m.SOCKET.name)
    events.clear()
    remove(lambda:True, lambda restart:events.append(("refresh",restart)))
    assert events==[("stop",m.SOCKET.name),("daemon-reload",),("refresh",not shared)]

def reject(action):
    try:
        action()
    except (RuntimeError, OSError):
        return
    raise AssertionError("Operation should have stopped")

def main(tmp):
    assert sha(DST.read_bytes())==DST.with_suffix(".zip.sha256").read_text().split()[0]
    with zipfile.ZipFile(DST) as z:
        assert not z.testzip()
        assert all(Path(n).parent==Path("K4-DXCluster") for n in z.namelist())
        z.extractall(tmp)
    kit=tmp/"K4-DXCluster"
    subprocess.run(["bash","-n","Install-K4-DXCluster"],cwd=kit,check=True)
    subprocess.run(["sha256sum","--strict","-c","SHA256SUMS"],cwd=kit,check=True)
    m=load(kit/"offline.py")
    load(kit/"usb_media.py")
    partitions=load(kit/"target_partitions.py").partitions
    part=dict(type="part",path="/dev/sda3",size=40000,ro=False,rm=False,fstype="ext4",mountpoints=[None])
    disk=dict(type="disk",tran="sata",rm=False,ro=False,mountpoints=[None],children=[part])
    assert partitions([disk])==[(40000,"/dev/sda3")]
    for patch in [dict(tran="usb"),dict(ro=True),dict(rm=True),
                  dict(children=[dict(part,mountpoints=["/"])]),
                  dict(children=[part,dict(part,mountpoints=["/run/archiso/bootmnt"])])]:
        assert not partitions([{**disk,**patch}])
    print("PASS checksums, launcher syntax, USB, rescue disk and mounted partition exclusion")
    base=tmp/"radio"
    def put(rel,data):
        path=base/rel
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
    put("etc/fstab",b"/dev/root / auto defaults 1 1\n")
    for name in m.FIRMWARE:
        path=ROOT.parent/"K4 Firmware/analysis/kui-runtime-cache"/name
        if not path.is_file():
            path=ROOT.parent/"K4 Firmware/firmware"/name
        put(name,path.read_bytes())
    put("root/.config/k4-dxcluster/settings.json",b'{"startup":true}')
    put("etc/passwd",b"k4user:x:990:986::/home/k4user:/bin/false\n")
    put("etc/group",b"k4user:x:986:\n")
    put("home/k4user/keep",b"shared state")
    def snapshot():
        return {str(p.relative_to(base)):os.readlink(p) if p.is_symlink() else sha(p.read_bytes())
                for p in base.rglob("*") if not p.is_dir()}
    fresh=snapshot()
    a,c=m.plan(base)
    assert a=="INSTALL" and m.HOST in c
    reject(lambda:m.apply(base,c,fail))
    assert snapshot()==fresh
    m.apply(base,c)
    assert m.plan(base)==("CURRENT",{})
    assert (base/m.LINK).resolve()==base/m.SOCKET
    active=snapshot()
    a,c=m.plan(base,True)
    assert a=="UNINSTALL"
    reject(lambda:m.apply(base,c,fail))
    assert snapshot()==active
    m.apply(base,c)
    assert snapshot()==fresh
    m.apply(base,m.plan(base)[1])
    test_live(base,kit,m,snapshot,False)
    assert snapshot()==fresh
    print("PASS R40 fresh install, enabled socket, repeat install, rollback and uninstall")
    m.apply(base,m.plan(base)[1])
    for name in ("10-ft8.app","20-pat.app","30-invaders.app"):
        put(m.ENTRIES/name,b"existing Fn app\n")
    m.apply(base,m.plan(base,True)[1])
    before=snapshot()
    m.apply(base,m.plan(base)[1])
    test_live(base,kit,m,snapshot,True)
    assert snapshot()==before
    print("PASS embedded uninstaller, busy cancellation, rollback, k4user, shared Fn apps and settings")
    a,c=m.plan(base)
    assert m.HOST not in c and m.ENTRIES/"40-dxcluster.app" in c
    m.apply(base,c)
    assert (base/m.LIB).read_bytes()==(kit/m.LIB.name).read_bytes()
    put(m.LIB,b"changed")
    reject(lambda:m.plan(base,True))
    put(m.LIB,(kit/m.LIB.name).read_bytes())
    m.apply(base,m.plan(base,True)[1])
    assert snapshot()==before
    (base/m.APP).symlink_to(base/m.ROW)
    reject(lambda:m.plan(base))
    (base/m.APP).unlink()
    put(m.HOST,b"unexpected")
    reject(lambda:m.plan(base))
    put(m.HOST,(kit/m.HOST.name).read_bytes())
    put("usr/sbin/kui",b"unexpected")
    reject(lambda:m.plan(base))
    print("PASS shared Fn row, settings preserved, modified files, symlinks, unknown host and firmware")

if __name__=="__main__":
    if len(sys.argv)==2:
        DST=Path(sys.argv[1]).resolve()
    os.umask(0o022)
    with tempfile.TemporaryDirectory() as d:
        main(Path(d))
