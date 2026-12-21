"""Build the K4 Fn application and run isolated tests. No deployment steps."""
from build_support import *
from installer.bundle import bundle
from installer.update import VERSION
import shutil,hashlib
row=fw/'kui-ft8'
lib="libk4dxcluster.so"
libs=f"{fw}/kui-wsl:{rt}/lib:{rt}/usr/lib:{sdk}/extra-libs"
def compile_app(tmp,test=False,screen=False):
    data=(row/'receiver/cty.dat').read_bytes()
    notice=(row/'LICENSES/cty.dat_copyright.txt').read_bytes()
    (tmp/'maintenance.inc').write_bytes(
        f'static const char dxVersion[]="{VERSION}";\n'.encode()+
        b'static const char maintenanceScript[]=R"dxmaint('+bundle(notice).encode()+b')dxmaint";\n')
    (tmp/'countries.inc').write_bytes(b'static const char countryData[]=R"cty('+data+b')cty";\n'
        b'__attribute__((used)) static const char notice[]=R"notice('+notice+b')notice";\n')
    src=here/('screen_test.cpp' if screen else 'coretest.cpp' if test else 'dxcluster.cpp')
    target=tmp/('coretest' if test else lib)
    inc=[f'-I{qt}/include',*[f'-I{qt}/include/{v}' for v in ['QtCore','QtGui','QtWidgets','QtNetwork']],
         f'-I{here}/shared',f'-I{here}',f'-I{tmp}','-DQT_NO_DEBUG','-DQT_WIDGETS_LIB','-DQT_GUI_LIB','-DQT_CORE_LIB']
    if not test:
        sp.run(['qemu-x86_64','-L',rt,rt/'lib/ld-linux-x86-64.so.2','--library-path',f'{rt}/usr/lib:{rt}/lib',qt/'bin/moc',*inc,src,'-o',tmp/'dxcluster.moc'],check=True)
    if not (tmp/'GL').is_symlink():
        (tmp/'GL').symlink_to('/usr/include/GL')
        (tmp/'KHR').symlink_to('/usr/include/KHR')
    start=['-no-pie',cross/'x86_64-linux-gnu/lib/crt1.o'] if test else ['-shared']
    sp.run([cross/'bin/x86_64-linux-gnu-g++-13','-O2','-Wall','-Wextra','-fPIC','-std=c++14',*inc,
            '-nostdlib',*start,gcc/'crtbeginS.o',src,f'-L{rt}/usr/lib',f'-L{rt}/lib',
            '-l:libQt5Widgets.so.5','-l:libQt5Gui.so.5','-l:libQt5Network.so.5','-l:libQt5Core.so.5',
            '-l:libstdc++.so.6','-l:libgcc_s.so.1','-l:libm.so.6','-l:libc.so.6',gcc/'crtendS.o',
            '-Wl,--allow-shlib-undefined,-z,defs','-o',target],env={**os.environ,'LD_LIBRARY_PATH':str(cross/'lib/aarch64-linux-gnu')},check=True)
    return target

def main(tmp,task):
    target=compile_app(tmp,task in ('test','screens'),task=='screens')
    if task in ('test','screens'):
        from test_usb import verify as check_usb
        check_usb()
        (tmp/'plugins/platforms').mkdir(parents=True)
        (tmp/'plugins/platforms/libqoffscreen.so').symlink_to((here/'.build/libqoffscreen.so').resolve(strict=True))
        result=here/'results/screens'
        result.mkdir(parents=True,exist_ok=True)
        sp.run(['qemu-x86_64','-L',rt,rt/'lib/ld-linux-x86-64.so.2','--library-path',libs,target,str(result)],cwd=tmp,
               env=dict(PATH=os.environ['PATH'],HOME=str(tmp),QT_QPA_PLATFORM='offscreen',XDG_RUNTIME_DIR=str(tmp),
                        QT_PLUGIN_PATH=str(tmp/'plugins'),FONTCONFIG_FILE=str(sdk/'lcd-fonts.conf'),
                        LIBGL_ALWAYS_SOFTWARE='1',LIBGL_DRIVERS_PATH=str(rt/'usr/lib/dri'),EGL_PLATFORM='surfaceless'),check=True,timeout=120)
        return
    if task!='build':
        from integration import verify
        verify(tmp,target,task)
    out=here/'.build/app'
    out.mkdir(exist_ok=True,parents=True)
    shutil.copyfile(target,out/lib)
    shutil.copyfile(row/'LICENSES/cty.dat_copyright.txt',out/'cty.dat_copyright.txt')
    shutil.copyfile(here/'installer/usb_media.py',out/'usb_media.py')
    shutil.copyfile(here/'dxusb.py',out/'dxusb.py')
    print('BUILT',out/lib,hashlib.sha256(target.read_bytes()).hexdigest())

if __name__=='__main__':
    if {n for _,n in socket.if_nameindex()}!={'lo'}:raise SystemExit('Use the isolated loopback namespace')
    with tempfile.TemporaryDirectory() as d:main(Path(d),sys.argv[1])
