"""Optional, out-of-process update check. Never send player or installation data."""
import ctypes, hashlib, json, os, platform, re, subprocess, sys, tempfile, time, urllib.request, zipfile
from pathlib import Path

VERSION = '0.8.0-beta.2'
REPO = 'smallbatchworks/super-melee-64-community'
MAC = sys.platform == 'darwin'

def version(tag):
    m = re.fullmatch(r'v?(\d+)\.(\d+)\.(\d+)(?:-beta\.(\d+))?', tag)
    if not m:
        return ()
    return tuple(map(int,m.groups()[:3])) + (m[4] is None, int(m[4] or 0))

def candidate(releases, mac=MAC):
    for release in sorted(releases,key=lambda r:version(r['tag_name']),reverse=True):
        tag=release['tag_name']
        if release['draft'] or version(tag)<=version(VERSION):
            continue
        name='SuperMelee64-'+tag.lstrip('v')+('-mac-source-kit.zip' if mac else '-Windows-Standalone-Setup.zip')
        for asset in release['assets']:
            digest=asset.get('digest') or ''
            if asset['name']==name and re.fullmatch('sha256:[a-f0-9]{64}',digest):
                bullets=[]
                for line in (release.get('body') or '').splitlines():
                    if line.startswith(('- ','* ')):
                        bullets.append('• '+re.sub(r'[*#' + chr(96) + r']','',line[2:])[:140])
                return tag,name,digest[7:],'\n'.join(bullets[:6] or ['• New installer available for your system.'])

def prompt(message):
    if MAC:
        script='on run argv\n display dialog (item 1 of argv) with title "Super Melee 64" buttons {"Later","Install"} default button "Install" cancel button "Later"\nend run'
        return subprocess.run(['/usr/bin/osascript','-e',script,message]).returncode==0
    return ctypes.windll.user32.MessageBoxW(None,message,'Super Melee 64',0x10024)==6

def wait_game(pid):
    if MAC:
        while True:
            try: os.kill(pid,0)
            except ProcessLookupError: return
            time.sleep(1)
    else:
        kernel=ctypes.WinDLL('kernel32')
        kernel.OpenProcess.restype=ctypes.c_void_p
        handle=kernel.OpenProcess(0x100000,False,pid)
        if handle:
            kernel.WaitForSingleObject(ctypes.c_void_p(handle),-1)
            kernel.CloseHandle(ctypes.c_void_p(handle))

def main(pid):
    with urllib.request.urlopen('https://api.github.com/repos/'+REPO+'/releases?per_page=20',timeout=8) as response:
        update=candidate(json.loads(response.read(2000000)))
    if not update:return
    tag,name,digest,summary=update
    if not prompt('Update to '+tag+'?\n\n'+summary+'\n\nDownload now and open setup when the game closes?'):return
    folder=Path(tempfile.mkdtemp(prefix='SuperMelee64-'))
    archive=folder/name
    sha=hashlib.sha256()
    with urllib.request.urlopen('https://github.com/'+REPO+'/releases/download/'+tag+'/'+name,timeout=60) as src,archive.open('xb') as dst:
        for data in iter(lambda:src.read(262144),b''):
            dst.write(data);sha.update(data)
    if sha.hexdigest()!=digest:raise ValueError('Checksum mismatch')
    with zipfile.ZipFile(archive) as z:
        for member in z.infolist():
            if member.filename.startswith('/') or '..' in member.filename.split('/') or '\\' in member.filename or ':' in member.filename or member.external_attr>>28==10:
                raise ValueError('Invalid installer path')
        if not MAC:z.extractall(folder)
    if MAC:subprocess.run(['/usr/bin/ditto','-x','-k',str(archive),str(folder)],check=True)
    wait_game(pid)
    if MAC:subprocess.run(['/usr/bin/open',str(folder/archive.stem/'Install Super Melee 64.app')],check=True)
    else:os.startfile(str(folder/('SuperMelee64-'+tag.lstrip('v'))/'Install Community Patch.cmd'))

if __name__=='__main__':
    try:main(int(sys.argv[1]))
    except Exception as error:print('Update check unavailable:',type(error).__name__)
