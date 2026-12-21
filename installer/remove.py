"""Operations for a confirmed removal, embedded alongside the installer inventory."""
import signal
import socket
import subprocess


def remove_live(root, hashes, control, idle, refresh):
    _, changes = plan(root, remove=True, live_hashes=hashes)
    require(idle(), "Radio busy")
    # Only DX Cluster owns this socket. Never modify k4user, shared accounts,
    # other apps' service units, their registrations, or the user's settings.
    def finish():
        control("daemon-reload")
        require(idle(), "Radio busy")
        refresh(HOST in changes)
    try:
        control("stop", SOCKET.name)
        apply(root, changes, finish)
    except BaseException:
        control("daemon-reload")
        control("start", SOCKET.name)
        raise


def service(*args):
    subprocess.run(["/bin/systemctl", *args], check=True, timeout=12)


def receiving():
    with socket.create_connection(("::1",9200),timeout=2) as radio:
        radio.sendall(b"TQ;")
        return radio.makefile("rb").read(4)==b"TQ0;"


def run_live(pid, action, ticket=None):
    root = Path("/")
    proc = Path("/proc")/str(pid)
    lcd = b"/usr/sbin/kui\0ip=127.0.0.1\0--no-sandbox\0"
    def same_lcd():
        require((proc/"cmdline").read_bytes()==lcd, "Display changed")
    same_lcd()
    trusted(root/LIB)
    # Match the installed library to the file mapped in the requesting LCD.
    inode = str((root/LIB).stat().st_ino)
    maps = [s.split(None,5) for s in (proc/"maps").read_text().splitlines()]
    require(any(len(f)==6 and f[4]==inode and f[5]==str(root/LIB) for f in maps),
            "Display has a different DX Cluster version")
    hashes = dict(EXPECTED)
    hashes[LIB.name] = digest((root/LIB).read_bytes())
    if action in ("--scan", "--update"):
        update_live(root, hashes, pid, lcd, same_lcd, ticket)
        return
    if action == "--check":
        _,changes=plan(root,remove=True,live_hashes=hashes)
        print("Verified removal inventory", sorted(map(str,changes)))
        return
    def refresh(remove_host):
        same_lcd()
        if remove_host:
            service("--no-block","restart","ksrv.service")
        else:
            os.kill(pid,signal.SIGTERM)
    remove_live(root, hashes, service, receiving, refresh)


if __name__=="__main__":
    os.umask(0o022)
    require(os.geteuid()==0 and (
        (len(sys.argv)==3 and sys.argv[1] in ("--check","--remove","--scan")) or
        (len(sys.argv)==4 and sys.argv[1]=="--update" and re.fullmatch("[a-f0-9]{64}",sys.argv[3]))),
        "Invalid maintenance request")
    try:
        run_live(int(sys.argv[2]),sys.argv[1],*sys.argv[3:])
    except RuntimeError as error:
        print("ERROR", str(error), flush=True)
        sys.exit(1)
