"""A private cluster, Fn host and KUI driven by probe.cpp inside an isolated test namespace."""
from build_support import *
from installer.registration import next_fn_entry
import shutil,json,datetime

class Cluster(socketserver.BaseRequestHandler):
    def handle(self):
        self.request.sendall(b'\xff\xfb\x01login: ')
        data=b''
        while b'\n' not in data:
            block=self.request.recv(128)
            if not block:return
            data+=block
        assert b'K4TEST\r\n' in data and b'\xff\xfe\x01' in data,data
        print('CLUSTER LOGIN OK',flush=True)
        self.server.logins+=1
        self.server.login.set()
        stream=['Welcome',
                'DX de K1ABC: 14060 N5ABC FT8 -12 dB',
                'DX de W1ABC: 14061.50 F5ABC CW CQ',
                'DX de K3LR: 14061.500 VE3TEST CW',
                'DX de W3LPL: 14086.5 DL5XYZ SSB simplex',
                'DX de K1ZZ-#: 7050.0 K3LR CW 29 dB',
                'DX de JA1DX: 7000 W6XYZ CW CQ',
                'DX de W3LPL: 14061.5 JA1ABC CW UP 2']
        self.request.sendall(('\r\n'.join(stream)+'\r\n').encode())
        for message in self.request.makefile("rb"):
            if message.strip()==b'SH/DX':
                stamp=(datetime.datetime.now(datetime.timezone.utc)-datetime.timedelta(minutes=7)).strftime('%d-%b-%Y %H%MZ')
                extra=''.join(f"  {21030+i}.0 N{i}DX {stamp} CQ DX <K6ABC>\r\n" for i in range(20))
                self.request.sendall((
                    extra+
                    f"  21201.0 VK2XYZ {stamp} CQ DX <W6ABC>\r\n"
                    f"  28022.5 EA5DX {stamp} CW <VE7XX>\r\n"
                    f"  18082.1 JA7DX {stamp} UP 1 <K6ABC>\r\n"
                    f"  10107.3 ZL2ABC {stamp} CW <VE3XX>\r\n").encode())
                self.server.history.set()

def verify(tmp,target,task):
    hdmi=task=='hdmi'
    if hdmi:task='r40'
    fast=task.startswith("hold")
    if fast:task='r'+task[4:]
    assert task in ('r40','r41')
    result=Path(os.environ.get('DX_RESULT',here/'results'/(('gesture-' if fast else 'app-')+task))).resolve()
    if hdmi:result=result.parent/'hdmi-external'
    result.mkdir(parents=True,exist_ok=True)
    for folder in ('generic','platforms'):(tmp/'plugins'/folder).mkdir(parents=True)
    (tmp/'plugins/platforms/libqoffscreen.so').symlink_to((here/'.build/libqoffscreen.so').resolve(strict=True))
    build(tmp)
    row=here/'shared'
    build(tmp,source=row/'fnrow.cpp',library=tmp/'plugins/generic/libk4fnrow.so',
          options=['-I'+str(row),'-DK4_FN_OFFSCREEN_FIXTURE'])
    relative='/opt/k4-dxcluster/plugins/generic/libk4dxcluster.so'
    plugin=tmp/relative[1:]
    plugin.parent.mkdir(parents=True)
    shutil.copyfile(target,plugin)
    entries=tmp/'opt/k4-fn-row/apps.d'
    entries.mkdir(parents=True)
    next_fn_entry(entries).write_text(relative+' k4dxcluster\n')
    node=Server(('127.0.0.1',0),Cluster)
    node.logins=0
    node.login=threading.Event()
    node.history=threading.Event()
    settings=tmp/'.config/k4-dxcluster/settings.json'
    settings.parent.mkdir(parents=True)
    settings.write_text(json.dumps(dict(host='127.0.0.1',port=node.server_address[1],login='K4TEST',startup=True)))
    peers=[node]
    for port in (9200,9201):
        peer=Server(('127.0.0.44',port),Peer)
        peer.menu_test=True
        peer.commands=[]
        peers.append(peer)
    for p in peers:threading.Thread(target=p.serve_forever,daemon=True).start()
    kui=(rt if task=='r40' else fw/'analysis/R41.FT1')/'usr/sbin/kui'
    env=dict(PATH=os.environ['PATH'],HOME=str(tmp),XDG_RUNTIME_DIR=str(tmp),QT_QPA_PLATFORM='offscreen',
             QT_PLUGIN_PATH=str(tmp/'plugins'),QEMU_LD_PREFIX=str(rt),QT_QUICK_BACKEND='software',
             LIBGL_ALWAYS_SOFTWARE='1',LIBGL_DRIVERS_PATH=str(rt/'usr/lib/dri'),EGL_PLATFORM='surfaceless',
             FONTCONFIG_FILE=str(sdk/'lcd-fonts.conf'),DX_RESULT=str(result),DX_APP_TEST='1',DX_MENU_TEST='1')
    if task=='r40':env.update(DX_CONFIRM_TEST='1',DX_PINNED_FN='1')
    if fast:env['DX_HOLD_ONLY']='1'
    libs=f"{fw}/kui-wsl:{rt}/lib:{rt}/usr/lib:{sdk}/extra-libs"
    command=['qemu-x86_64','-L',rt,'-E','LD_LIBRARY_PATH='+libs,kui,'ip=127.0.0.44','-plugin','k4fnrow']
    if hdmi:
        with sp.Popen(command,cwd=tmp,env=env,stdout=sp.DEVNULL,stderr=sp.STDOUT) as lcd:
            try:
                assert node.history.wait(90),'LCD did not load spots'
                run=sp.run(command+['--no-sandbox','PAN','-plugin','dxprobe'],
                           cwd=tmp,env=env,stdout=sp.PIPE,stderr=sp.STDOUT,timeout=300)
                sys.stdout.buffer.write(run.stdout)
                run.check_returncode()
                assert lcd.poll() is None and node.logins==1
                assert b'HDMI COMPLETE' in run.stdout and b'PAGE "external-details"' in run.stdout
                views=[s for s in run.stdout.splitlines() if b'DX pane' in s]
                assert any(b' 60 ' in s and b'JA1ABC@' in s for s in views),views
                assert any(b' 35 ' in s and b'JA1ABC@' in s for s in views),views
                assert any(b' 35 ' in s and b'W6XYZ@' in s for s in views),views
                assert all(b'N5ABC@' not in s for s in views)
                commands=peers[1].commands
                assert b'FA00014061500' in commands and b'FB00007000000' in commands,commands[-20:]
                print('PASS R40 simultaneous LCD and HDMI, single login, filtered spots, independent waterfall, dual VFO tuning and details')
                return
            finally:
                lcd.kill()
    run=sp.run(command+['-plugin','dxprobe'],
           cwd=tmp,env=env,stdout=sp.PIPE,stderr=sp.STDOUT,timeout=480)
    sys.stdout.buffer.write(run.stdout)
    run.check_returncode()
    assert b'emit panHold()' not in run.stdout, 'native hold fired on a label'
    assert b'emit tap()' not in run.stdout, 'native tap fired on a label'
    assert b'PAGE "hold"' in run.stdout and b'PAGE "confirm"' in run.stdout
    assert b'PAGE "touch-hold"' in run.stdout
    assert b'JA1ABC@105' in run.stdout and b'W6XYZ@105' in run.stdout
    if not fast:
        assert (b'FN SLOT 3' if task=='r40' else b'FN SLOT 1') in run.stdout
        assert b'PAGE "uninstall"' in run.stdout
        assert b'PAGE "update"' in run.stdout
        assert node.history.is_set()
        assert all(b'PAGE "'+p+b'"' in run.stdout for p in (b'usb',b'raw',b'location',b'keyboard',b'lists',b'countries',b'states',b'area-keyboard'))
        assert b'PAGE "connection"' in run.stdout and b'PAGE "filters"' in run.stdout
        assert b'QSize(420, 132) 50 ("JA1ABC@105", "DL5XYZ@315", "VE3TEST@105")' in run.stdout
        assert b'QSize(420, 274) 50 ("JA1ABC@105", "DL5XYZ@315", "VE3TEST@105", "F5ABC@105")' in run.stdout
    assert node.login.is_set()
    commands=peers[1].commands
    assert commands.count(b'FB00007000000')==1,commands[-20:]
    assert b'FA00014061500' in commands and b'FB00007000000' in commands,commands[-20:]
    assert not any(c.startswith((b'TX',b'TS0',b'TS1',b'SWT',b'SWH')) for c in commands),commands[-20:]
    assert (b'FB00014063500' in commands)==(task=='r40'),commands[-20:]
    assert (b'FT1' in commands or b'SP1' in commands)==(task=='r40'),commands[-20:]
    assert json.loads(settings.read_text())['login']=='K4TEST'
    print('PASS',task,'hold' if fast else 'Fn and hold', 'login, both VFOs, split handling and no TX commands')
