"""K4 Fn row registration in filename order."""
import re

def require(ok, message):
    if not ok:
        raise RuntimeError(message)

def next_fn_entry(directory):
    # The host sorts names and packs buttons from the left. A gap in
    # registration numbers is not an empty button between existing apps.
    entries=sorted(p for p in directory.iterdir()
                   if re.fullmatch(r'[0-9]{2}-[a-z0-9][a-z0-9-]{0,47}\.app',p.name)
                   and not p.is_symlink() and p.is_file())
    require(not any(b'k4dxcluster' in p.read_bytes() for p in entries),
            'DX Cluster is already registered')
    require(len(entries)<7,'Fn row full')
    if not entries:
        return directory/'10-dxcluster.app'
    last=entries[-1].name
    number=int(last[:2])
    if number<99:
        return directory/f'{min(99,(number//10+1)*10):02d}-dxcluster.app'
    # At priority 99, use the name as the tie breaker without renaming peers.
    for n in range(39):
        name='99-'+'z'*n+'dxcluster.app'
        if name>last:
            return directory/name
    name='99-'+'z'*48+'.app'
    require(name>last,'No registration name sorts after the last Fn app')
    return directory/name
