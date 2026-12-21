"""Offline tests only. Exercise the reader in a private temporary directory."""
import json
import os
from pathlib import Path
import tempfile
from dxusb import request, MAX

def verify():
    with tempfile.TemporaryDirectory() as name:
        root=Path(name)
        data=b'<CALL:4>K3LR<EOR>'
        (root/'log.ADI').write_bytes(data)
        (root/'other.txt').write_bytes(data)
        (root/'link.adif').symlink_to(root/'other.txt')
        (root/'huge.adi').touch()
        with (root/'huge.adi').open('wb') as f:
            f.truncate(MAX+1)
        fd=os.open(root,os.O_RDONLY|os.O_DIRECTORY)
        try:
            listing=json.loads(request(fd,'1','LIST').split(b'\n',1)[1])
            assert list(listing.values())==['log.ADI']
            key=next(iter(listing))
            assert request(fd,'1',key)==b'ADIF\n'+data
            assert request(fd,'2',key).startswith(b'ERROR')
            assert request(fd,'1','../other.txt').startswith(b'ERROR')
            (root/'log.ADI').write_bytes(data*2)
            assert request(fd,'1',key).startswith(b'ERROR')
        finally:
            os.close(fd)
    print('PASS USB selection, stale media, symlink, path and size checks')
if __name__=='__main__':verify()
