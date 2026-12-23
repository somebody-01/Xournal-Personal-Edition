"""Build only. This script never runs the installer, application or uninstaller."""
import argparse, hashlib, os, re, shutil, subprocess, sys
from pathlib import Path

# This is the dependency set of the verified local MSYS2 codec build.
CODECS=('libheif.dll','libaom.dll','libdav1d-7.dll','libde265-0.dll','libkvazaar-7.dll',
        'libopenh264-8.dll','libopenjph-0.33.dll','librav1e.dll','libSvtAv1Enc-4.dll',
        'libx264-165.dll','libx265-217.dll','libcryptopp.dll')
LICENSES=('libheif','aom','dav1d','libde265','kvazaar','openh264','openjph','rav1e','svt-av1','crypto++')

def write(path,rows):
    path.write_text('\n'.join(rows)+'\n',encoding='utf-8-sig',newline='\r\n')
def tree(folder,prefix=''):
    return sorted(prefix+f.relative_to(folder).as_posix().replace('/','\\') for f in folder.rglob('*') if f.is_file())
def q(n):
    if (any(x in n for x in ['"','*','?','$','\n','\r',':']) or '..' in n.split('\\') or n.startswith('\\')):
        raise ValueError('Unsupported path: '+n)
    return '"$INSTDIR\\'+n+'"'
def remove(names):
    return ['IfFileExists '+q(n)+' 0 +2\nDelete '+q(n) for n in names]

def check_cpp_runtime(folder):
    """Reject mismatched MinGW runtime libraries before creating an upgrade."""
    def inspect(filename):
        return subprocess.check_output(
            ['objdump', '-p', str(folder / filename)], text=True, errors='replace'
        )

    # MinGW64 and UCRT64 both ship libstdc++-6.dll but their C++ symbols differ.
    library = 'libstdc++-6.dll'
    exports = set(re.findall(r'^\s*\[\s*\d+\]\s+(?:\+base\[\s*\d+\]\s+[\da-fA-F]+\s+)?(\S+)',
                             inspect(library).split('[Ordinal/Name Pointer] Table')[-1], re.MULTILINE))
    for program in ('xournalpp.exe', 'XournalPP-Personal.exe'):
        table = inspect(program)
        block = re.search(r'DLL Name: ' + re.escape(library) + r'\n(.*?)(?:\n\s*\n|\Z)',
                          table, re.IGNORECASE | re.DOTALL)
        if not block:
            continue  # The program can also be built with a statically linked C++ runtime.
        imports = set(re.findall(r'^\s*[0-9a-fA-F]+\s+(?:<none>\s+)?[0-9a-fA-F]+\s+(\S+)',
                                 block.group(1), re.MULTILINE))
        if not imports or not exports:
            raise ValueError('Cannot inspect the C++ runtime imports for ' + program)
        missing = imports - exports
        if missing:
            raise ValueError(f'{program} requires {len(missing)} missing symbols from {library}. '
                             'Rebuild with the MinGW64 toolchain matching the Personal runtime.')

def compile_upgrade(output, payload, version, size):
    import importlib.util
    here = Path(__file__).resolve().parent
    spec = importlib.util.spec_from_file_location('upgrade', here / 'upgrade.py')
    engine = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(engine)
    engine.build_upgrade(output, here / 'previous.json', payload, version, (size + 1023) // 1024)


def main():
    parser=argparse.ArgumentParser()
    for key in ('source','build','runtime','makensis','output','scratch'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--codec-prefix',type=Path)
    opt=parser.parse_args()
    source,build,rt,exe,out,scratch=[getattr(opt,k).resolve() for k in ('source','build','runtime','makensis','output','scratch')]
    if out.exists(): raise FileExistsError(out)
    if any(p.is_symlink() or getattr(p,'is_junction',lambda:False)() for p in rt.rglob('*')):
        raise ValueError("Unexpected link in package input.")
    if scratch.exists() and any(scratch.iterdir()):raise ValueError("Choose a new, empty scratch folder.")
    scratch.mkdir(parents=True,exist_ok=True)
    out.parent.mkdir(parents=True,exist_ok=True)
    if scratch.is_relative_to(rt):raise ValueError("Do not build inside payload.")
    payload=scratch/'payload'
    payload.mkdir()
    # Use the current UI and translation, never older copies from the runtime.
    # Skip these before creating hard links to avoid modifying the runtime.
    overlays = {
        Path('share/xournalpp/ui/about.glade'): source/'ui/about.glade',
        Path('share/locale/zh_CN/LC_MESSAGES/xournalpp.mo'): build/'po/zh_CN.gmo',
    }
    for part in ('bin','share','lib','licenses'):
        for p in (rt/part).rglob('*'):
            if not p.is_file():continue
            if p.relative_to(rt) in overlays:continue
            if p.name.lower().endswith(('.dll.a','.pdb','.lib','.bak','.tmp','.log')):continue
            if p.name.lower() in ('gtk3-demo.exe','xournalpp.exe','xournalpp-wrapper.exe','xournalpp-personal.exe'):continue
            if p.name.lower().startswith('gtk3-demo') and p.suffix.lower()=='.png':continue
            if opt.codec_prefix and p.name.lower() in {n.lower() for n in CODECS}:continue
            if opt.codec_prefix and p.name.lower()=='libpixbufloader-heif.dll':continue
            target=payload/p.relative_to(rt)
            target.parent.mkdir(parents=True,exist_ok=True)
            if os.environ.get('XPP_LINK_WORKFILES')=='1':
                os.link(p,target)
            else:shutil.copy2(p,target)
    for name, original in overlays.items():
        target = payload/name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(original, target)
    if opt.codec_prefix:
        prefix=opt.codec_prefix.resolve()
        for n in CODECS:shutil.copy2(prefix/'bin'/n,payload/'bin'/n)
        module='lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-heif.dll'
        shutil.copy2(prefix/module,payload/module)
        for group in LICENSES:
            directory=prefix/'share/licenses'/group
            for p in directory.iterdir():
                if p.is_file():
                    target=payload/'licenses'/group/p.name
                    target.parent.mkdir(parents=True,exist_ok=True)
                    if not target.exists():shutil.copy2(p,target)
        write(payload/'licenses'/'components.txt',[
          'HEIF/AVIF dependencies from the local MSYS2 MinGW64 runtime.',
          'See the individual license folders. x264 and x265 use GPL v2 (see LICENSE.txt in the application directory).',
          *CODECS])
    for dll in CODECS:
        if not (payload/'bin'/dll).is_file():raise FileNotFoundError(dll)
    for old,new in [('xournalpp.exe','xournalpp.exe'),('xournalpp-wrapper.exe','XournalPP-Personal.exe')]:
        shutil.copy2(build/old,payload/'bin'/new)
    check_cpp_runtime(payload/'bin')
    shutil.copy2(source/'LICENSE',payload/'LICENSE.txt')
    shutil.copy2(source/'AUTHORS',payload/'AUTHORS.txt')
    json_license=payload/'licenses/jsoncpp/LICENSE'
    json_license.parent.mkdir(parents=True,exist_ok=True)
    shutil.copy2(source/'third-party/jsoncpp/LICENSE',json_license)
    for test in ['bin/libgtk-3-0.dll','share/xournalpp/ui/about.glade','share/xournalpp/palettes/xournal.gpl','share/xournalpp/resources/default_template.tex']:
        if not (payload/test).is_file(): raise FileNotFoundError(test)
    # The personal UI and actions are compiled into xournalpp. Fontconfig still
    # needs its standard system font search paths relative to the executable.
    for f, target in [('fonts.conf', 'etc/fonts/fonts.conf'), ('COPYING', 'licenses/fontconfig/COPYING')]:
        dest = payload / target
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source/'windows-setup'/'fontconfig'/f, dest)
    main_files=tree(payload)
    names=main_files
    if len(set(n.casefold() for n in names))!=len(names):raise ValueError('Duplicate files')
    if max(map(len,names))>117:raise ValueError('Review directory length policy')
    dirs={str(d) for n in names for d in Path(n).parents if str(d)!='.'}
    write(scratch/'guard.nsh',['!insertmacro GuardFolder "'+p+'"' for p in sorted(dirs,key=lambda p:(p.count('\\'),p))])
    write(scratch/'files.nsh',remove(main_files))
    folders=[]
    for p in sorted(dirs,key=lambda p:(-p.count('\\'),p)):
        folders.append('RMDir '+q(p))
    write(scratch/'folders.nsh',folders)
    size=sum(p.stat().st_size for p in payload.rglob('*') if p.is_file())
    script = (source/'windows-setup'/'xournalpp.nsi').read_text(encoding='utf-8-sig')
    tag = re.search(r'^!define VER "(v[0-9]+\.[0-9]+\.[0-9]+)"', script, re.MULTILINE).group(1)
    compile_upgrade(scratch/'Upgrade.exe', payload, tag, size)
    flags=dict(SOURCE=source,APPICON=build/'src/win32/xournalpp.ico',PAYLOAD=payload,
               GENERATED=scratch,OUTPUT_INSTALLER_FILE=out,SIZE_KIB=(size+1023)//1024)
    proj=source/'windows-setup'/'xournalpp.nsi'
    command=[str(exe),'/NOCONFIG','/NOCD','/INPUTCHARSET','UTF8','/OUTPUTCHARSET','UTF8','/V3',
             *['/D'+k+'='+str(v) for k,v in flags.items()],str(proj)]
    print('files',len(main_files),'folders',len(dirs),'size',size,flush=True)
    subprocess.run(command,check=True,cwd=scratch)
    print('Built',out.name,out.stat().st_size,hashlib.sha256(out.read_bytes()).hexdigest(),flush=True)
if __name__=='__main__':main()
