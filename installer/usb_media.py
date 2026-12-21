"""Identify and read a single front-panel FAT volume in a private mount namespace."""
import contextlib
import hashlib
import os
from pathlib import Path
import re
import stat
import subprocess
import tempfile

BLOCKS = Path("/sys/class/block")
MOUNTINFO = Path("/proc/self/mountinfo")
FRONT_PORT = "1-3.1"


class UsbExportError(RuntimeError):
    pass


def _mounts():
    # Self-created mountpoint names contain no mountinfo escape characters.
    for line in MOUNTINFO.read_text(errors="replace").splitlines():
        fields = line.split()
        yield fields[4], (fields[2], fields[fields.index("-") + 1], fields[5].split(","))


def _drive():
    drives = []
    for block in BLOCKS.glob("sd*"):
        if not re.fullmatch(r"sd[a-z]+", block.name) or block.name == "sda":
            continue
        disk = block.resolve(strict=True)
        interface = next((p for p in disk.parents if (p / "bInterfaceClass").is_file()), None)
        if not interface or (interface / "bInterfaceClass").read_text().strip() != "08":
            continue
        if (disk / "removable").read_text().strip() != "1":
            continue
        front = any(p.name == FRONT_PORT for p in disk.parents)
        drives.append((disk, interface.parent, front))
    front_drives = [drive for drive in drives if drive[2]]

    if len(front_drives) != 1:
        raise UsbExportError("Insert one FAT32 flash drive in the front USB port.")
    return front_drives[0]


def _node_identity(dev, number):
    node = dev.lstat()
    if not stat.S_ISBLK(node.st_mode) or number != "%d:%d" % (os.major(node.st_rdev), os.minor(node.st_rdev)):
        raise UsbExportError("USB drive changed · retry")
    return node.st_ino, node.st_ctime_ns


def _identify(own_mount=None):
    disk, usb, _ = _drive()
    partitions = [p for p in disk.glob(disk.name + "*") if (p / "partition").exists()]
    if len(partitions) > 1:
        raise UsbExportError("Use a flash drive with a single FAT32 volume")
    volume = partitions[0] if partitions else disk
    occupied = {m[0] for path, m in _mounts() if path != own_mount}
    for block in [disk] + partitions:
        if (block / "dev").read_text().strip() in occupied or any((block / "holders").iterdir()):
            raise UsbExportError("USB drive busy. Retry when idle.")
    dev = Path("/dev") / volume.name
    number = (volume / "dev").read_text().strip()
    # Bind the chosen drive to this insertion, even when Linux reuses /dev/sdb1.
    identity = (str(volume), number, _node_identity(dev, number),
                (usb / "devnum").read_text().strip(), (volume / "size").read_text().strip())
    token = hashlib.sha256(repr(identity).encode()).hexdigest()
    return str(dev), number, token


def _run(args):
    return subprocess.run(args, check=True, timeout=10, stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE).stdout


def probe():
    dev, number, token = _identify()
    try:
        filesystem = _run(["/sbin/blkid", "-p", "-s", "TYPE", "-o", "value", dev]).strip()
    except subprocess.CalledProcessError:
        filesystem = b""
    if filesystem != b"vfat":
        raise UsbExportError("Use a single FAT32 volume.")
    return dev, number, token


@contextlib.contextmanager
def mounted(dev, number, token):
    mode = "ro"
    path = tempfile.mkdtemp(prefix="k4-dxcluster-", dir="/run")
    try:
        try:
            _run(["/bin/mount", "-n", "-i", "-t", "vfat", "-o",
                  mode + ",nodev,nosuid,noexec,umask=0077", dev, path])
        except (OSError, subprocess.SubprocessError) as error:
            raise UsbExportError("Could not mount the front USB drive read-only.") from error
        actual, filesystem, opts = dict(_mounts()).get(path, (None, None, []))
        if actual != number or filesystem != "vfat" or mode not in opts:
            raise UsbExportError("USB drive unavailable or mounted in the wrong mode")
        if ("rw" in opts or not {"nodev", "nosuid", "noexec"}.issubset(opts)):
            raise UsbExportError("Could not verify the read-only USB mount.")
        if _identify(path)[2] != token:
            raise UsbExportError("USB drive changed · select the drive again")
        # Pin this exact filesystem. An unplug must never redirect a read to /run.
        directory = os.open(path, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
        try:
            device = os.fstat(directory).st_dev
            if number != "%d:%d" % (os.major(device), os.minor(device)):
                raise UsbExportError("USB mount changed · retry")
            yield directory
            if _identify(path)[2] != token:
                raise UsbExportError("USB drive changed · try again")
        finally:
            os.close(directory)
    finally:
        try:
            if path in dict(_mounts()):
                _run(["/bin/umount", "-n", "-i", path])
            os.rmdir(path)
        except (OSError, subprocess.SubprocessError) as error:
            raise UsbExportError("USB release failed · leave drive connected") from error
