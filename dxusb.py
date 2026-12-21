"""Read-only front USB ADIF service. Run once per local socket connection."""
import hashlib
import json
import os
import re
import socket
import stat
import struct

MAX = 8 * 1024 * 1024

def request(directory, identity, command):
    """The client selects an opaque ID. A client-supplied path is never opened."""
    files = {}
    for name in os.listdir(directory):
        if not name.lower().endswith(('.adi', '.adif')) or not name.isprintable():
            continue
        info = os.stat(name, dir_fd=directory, follow_symlinks=False)
        if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= MAX:
            continue
        token = hashlib.sha256(repr((identity, name, info.st_size, info.st_mtime_ns)).encode()).hexdigest()
        files[token] = name
        if len(files) == 128:
            break
    if command == 'LIST':
        return b'LIST\n' + json.dumps(files,ensure_ascii=False).encode()
    if command not in files:
        return b'ERROR\nDrive changed. Rescan the front USB drive.'
    fd = os.open(files[command], os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=directory)
    with os.fdopen(fd, 'rb') as source:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= MAX:
            return b'ERROR\nInvalid ADIF file'
        data = source.read(MAX+1)
        if len(data) != info.st_size:
            return b'ERROR\nRead failed'
    return b'ADIF\n' + data

def serve(peer):
    uid = struct.unpack("3i",peer.getsockopt(socket.SOL_SOCKET,socket.SO_PEERCRED,12))[1]
    if uid != 0:
        return
    peer.settimeout(10)
    cmd = b''
    while len(cmd)<66 and not cmd.endswith(b'\n'):
        part = peer.recv(66-len(cmd))
        if not part:return
        cmd += part
    if not re.fullmatch(rb'(LIST|[0-9a-f]{64})\n',cmd):
        return
    import usb_media as usb
    try:
        dev,number,identity = usb.probe()
        with usb.mounted(dev,number,identity) as directory:
            reply = request(directory,identity,cmd[:-1].decode('ascii'))
    except usb.UsbExportError as e:
        reply = b'ERROR\n'+str(e).encode()
    except OSError:
        reply = b'ERROR\nUSB read failed. Rescan the drive.'
    peer.sendall(reply)

if __name__ == "__main__":
    with socket.socket(fileno=0) as client:
        serve(client)
