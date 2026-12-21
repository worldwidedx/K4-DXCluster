"""Front USB operations embedded in the installed LCD, never loaded from the drive."""
import time

ZIP_NAME = "K4-DXCluster-Install.zip"


def read_update(directory):
    try:
        fd = os.open(ZIP_NAME, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=directory)
    except FileNotFoundError:
        raise UsbExportError("Copy " + ZIP_NAME + " to the top level of the drive.")
    with os.fdopen(fd, "rb") as f:
        before = os.fstat(fd)
        require(stat.S_ISREG(before.st_mode) and 0 < before.st_size <= MAX_ZIP, BAD)
        data = f.read(MAX_ZIP + 1)
        after = os.fstat(fd)
        require(before.st_size == len(data) == after.st_size and
                before.st_mtime_ns == after.st_mtime_ns, "USB file changed. Check again.")
        return data


def candidate(confirmed=None):
    dev, number, token = probe()
    with mounted(dev, number, token) as directory:
        data = read_update(directory)
    ticket = digest(token.encode() + data)
    require(confirmed is None or confirmed == ticket, "Drive or ZIP changed. Check again.")
    version, payload = verify(data, VERSION, {**EXPECTED, HOST.name:HOST_SHA})
    return version, ticket, payload


def replace_plugin(root, hashes, payload, activate):
    plan(root, remove=True, live_hashes=hashes)  # read-only inventory
    path = root/LIB
    # Stage on the same filesystem. Retain the original inode until LCD startup succeeds.
    with tempfile.TemporaryDirectory(dir=(root/APP).parent) as tmp:
        previous = Path(tmp)/"previous"
        staged = Path(tmp)/"new"
        create(staged, payload)
        trusted(staged)
        os.link(path, previous)
        require(digest(previous.read_bytes()) == hashes[LIB.name], "App changed. Check again.")
        os.replace(staged, path)
        try:
            os.sync()
            plan(root, remove=True, live_hashes={**hashes, LIB.name:digest(payload)})
            activate()
        except BaseException:
            os.replace(previous, path)
            os.sync()
            raise


def restart_display(pid, lcd, same_lcd):
    same_lcd()
    require(receiving(), "Radio busy. Try again when idle.")
    os.kill(pid, signal.SIGTERM)
    # systemd owns this job independently of the old LCD.
    inode = str((Path("/")/LIB).stat().st_ino)
    deadline = time.monotonic() + 30
    stable, since = None, 0
    while time.monotonic() < deadline:
        time.sleep(.5)
        for proc in Path("/proc").glob("[0-9]*"):
            try:
                if (proc/"cmdline").read_bytes() != lcd:
                    continue
                maps = [s.split(None,5) for s in (proc/"maps").read_text().splitlines()]
                if any(len(f)==6 and f[4]==inode and f[5]=="/"+str(LIB) for f in maps):
                    if proc != stable:
                        stable, since = proc, time.monotonic()
                    elif time.monotonic() - since >= 5:
                        return
            except (FileNotFoundError, ProcessLookupError, PermissionError):
                continue
    raise RuntimeError("Display startup failed. Restoring the previous version.")


def update_live(root, hashes, pid, lcd, same_lcd, ticket):
    plan(root, remove=True, live_hashes=hashes)
    version, key, payload = candidate(ticket)
    if ticket is None:
        print("READY", version, key)
        return
    same_lcd()
    require(receiving(), "Radio busy. Try again when idle.")
    replace_plugin(root, hashes, payload, lambda:restart_display(pid, lcd, same_lcd))
