"""Offline test only. Use the local K4 firmware cache and WSL cross kit."""
from pathlib import Path
import os, subprocess as sp, socket, socketserver, threading, tempfile, sys
here=Path(__file__).resolve().parent
sdk=Path('/var/tmp/k4-ft8-sdk')
qt=sdk/'5.14.2/gcc_64'
fw=here.parent/'K4 Firmware'
rt=fw/'analysis/kui-runtime-cache'
cross=sdk/'cross/usr'
gcc=cross/'lib/gcc-cross/x86_64-linux-gnu/13'
def build(tmp,*,source=None,library=None,options=()):
    src=source or here/'probe.cpp'
    inc=[f'-I{qt}/include',*[f'-I{qt}/include/{v}' for v in ['QtCore','QtGui','QtWidgets']],f'-I{here}',f'-I{tmp}']
    inc.extend(options)
    sp.run(['qemu-x86_64','-L',rt,rt/'lib/ld-linux-x86-64.so.2','--library-path',f'{rt}/usr/lib:{rt}/lib',qt/'bin/moc',*inc,src,'-o',tmp/(src.stem+'.moc')],check=True)
    if not (tmp/'GL').is_symlink():
        (tmp/'GL').symlink_to('/usr/include/GL')
        (tmp/'KHR').symlink_to('/usr/include/KHR')
    target=library or tmp/'plugins/generic'/'libdxprobe.so'
    sp.run([cross/'bin/x86_64-linux-gnu-g++-13','-O2','-fPIC','-shared','-std=c++14',*inc,'-DQT_NO_DEBUG','-DQT_WIDGETS_LIB','-DQT_GUI_LIB','-DQT_CORE_LIB','-nostdlib',gcc/'crtbeginS.o',src,f'-L{rt}/usr/lib',f'-L{rt}/lib','-l:libQt5Widgets.so.5','-l:libQt5Gui.so.5','-l:libQt5Core.so.5','-l:libstdc++.so.6','-l:libgcc_s.so.1','-l:libc.so.6',gcc/'crtendS.o','-Wl,-z,defs','-o',target],env={**os.environ,'LD_LIBRARY_PATH':str(cross/'lib/aarch64-linux-gnu')},check=True)
    return target

class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True
class Peer(socketserver.BaseRequestHandler):
    def handle(self):
        buf=b''
        while chunk:=self.request.recv(4096):
            if self.server.server_address[1]==9201: continue
            *parts,buf=(buf+chunk).split(b';')
            for cmd in parts:
                if hasattr(self.server,'commands'):self.server.commands.append(cmd.strip())
                reply={b'MEDF':b'MEDF0000;',b'RDY':b'FA00014074000;FB00007025000;MD2;MD$2;SL2;RDY;',b'FA':b'FA00014074000;',b'FB':b'FB00007025000;',b'MD':b'MD2;',b'MD$':b'MD$2;',b'PING':b'PONG;'}.get(cmd.strip())
                if cmd.strip()==b'SC1': reply=b'#SPN50000;#SPN$100000;FC00014074000;FC$00007025000;SB1;#SCL80;#REF-120;#REF$-120;#WFH40;'
                if reply:
                    if getattr(self.server,'menu_test',False):
                        reply=reply.replace(b'#WFH40;',b'#WFH50;')
                    self.request.sendall(reply)
                else: print('CAT',cmd,flush=True)
