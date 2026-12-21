"""SystemRescue target discovery, adapted from the K4 MIDI and Keyboard Mapper."""
import json
import re
import sys


def partitions(disks):
    candidates = []
    for disk in disks:
        if (disk["type"] != "disk" or disk["tran"] == "usb" or disk["rm"]
                or disk["ro"]):
            continue
        # Exclude the entire rescue disk, even with unknown USB transport.
        pending = [disk]
        while pending:
            node = pending.pop()
            if "/run/archiso/bootmnt" in (node["mountpoints"] or []):
                break
            pending.extend(node.get("children", []))
        else:
            for part in disk.get("children", []):
                if (part["type"] == "part" and part["fstype"] == "ext4"
                        and not part["ro"] and not part.get("rm")
                        and not any(part["mountpoints"] or [])
                        and not part.get("children")
                        and re.fullmatch(r"/dev/[a-zA-Z0-9_-]+", part["path"])):
                    candidates.append((int(part["size"]), part["path"]))
    return sorted(candidates, reverse=True)


if __name__ == "__main__":
    for size, path in partitions(json.load(sys.stdin)["blockdevices"]):
        print(size, path)
