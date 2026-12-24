"""Offline rebuild using a Personal runtime from v1.0.4 through v1.0.9. Requires mingw-w64-x86_64-jsoncpp."""
from pathlib import Path
import os, sys, subprocess, argparse, hashlib
def main():
    cli=argparse.ArgumentParser()
    for k in ('setup','mingw','nsis','work'):
        cli.add_argument('--'+k,type=Path,required=True)
    cli.add_argument('--seven',type=Path,default=Path('C:/Program Files/7-Zip/7z.exe'))
    cli.add_argument('--jobs',type=int,default=6)
    args=cli.parse_args()
    source=Path(__file__).resolve().parents[1]
    setup=args.setup.resolve()
    mingw=args.mingw.resolve()
    root=args.work.resolve()
    nsis=args.nsis.resolve()
    seven=args.seven.resolve()
    cmake=mingw/'bin/cmake.exe'
    ninja=mingw/'bin/ninja.exe'
    for f in [setup,seven,nsis,cmake,ninja,mingw/'bin/g++.exe']:
        if not f.is_file():raise FileNotFoundError(f)
    with setup.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() not in {
            '6d20c72cc5e4c3b7ac811f76f4ea2969462efa2ba28ef8a2d8fe860a54e9486b',
            'bbf08f0f837fb6d6209835e5aa72eea960f4bca8b6a23d76fafd010551125fb1',
            'e2ff4e4bc2fb5087e518f9895796083d78fb7428e0f2d576e88ac8d94dc9d0c1',
            '82fd7dedb0734b77739a028040721c27f6c4df7586a3c2dc43a5e3a471a182b6',
            'a418a21e7317b7f38aa8b6f587ec2590b452e5ad8f859d6a8821c7033fb04742',
            '1faa69622c5c352a6672aecdd6a7c74b507aa08d40d23c02b9f3a99d3f0c29a0',
        }:
            raise ValueError('Use a Personal installer from v1.0.4 through v1.0.9 for the runtime.')
    root.mkdir(parents=True,exist_ok=False)
    env=os.environ.copy()
    env['PATH']=os.pathsep.join([str(mingw/'bin'),str(mingw.parent/'usr/bin'),str(Path(env['WINDIR'])/'System32'),env['WINDIR']])
    env.update(MSYSTEM='MINGW64',LANG='C.UTF-8',MSYS2_ARG_CONV_EXCL='*',
               PKG_CONFIG_PATH=os.pathsep.join([str(mingw/'lib/pkgconfig'),str(mingw/'share/pkgconfig')]),
               PKG_CONFIG_SYSTEM_INCLUDE_PATH=str(mingw/'include'),PKG_CONFIG_SYSTEM_LIBRARY_PATH=str(mingw/'lib'))
    env['TMP']=env['TEMP']=str(root/'tmp')
    (root/'tmp').mkdir()
    def run(*cmd):subprocess.run([str(c) for c in cmd],env=env,check=True,cwd=root)
    rt=root/'dependencies'
    run(seven,'x','-o'+str(rt),setup,'bin\\*','lib\\*','share\\*','licenses\\*','-r','-bd','-aos')
    b=root/'build'
    run(cmake,'-G','Ninja','-S',source,'-B',b,'-DENABLE_GTEST=OFF','-DENABLE_CPPTRACE=OFF',
        '-DCMAKE_BUILD_TYPE=Release',f'-DCMAKE_CXX_FLAGS_RELEASE=-O1 -DNDEBUG -ffile-prefix-map={source.as_posix()}=. -ffile-prefix-map={root.as_posix()}=. -ffile-prefix-map={mingw.parent.as_posix()}=/msys64',f'-DCMAKE_C_FLAGS_RELEASE=-O1 -DNDEBUG -ffile-prefix-map={source.as_posix()}=. -ffile-prefix-map={root.as_posix()}=. -ffile-prefix-map={mingw.parent.as_posix()}=/msys64',
        '-DFETCHCONTENT_FULLY_DISCONNECTED=ON','-DCMAKE_DISABLE_FIND_PACKAGE_Git=TRUE','-DCMAKE_INSTALL_PREFIX=C:/XournalPersonal')
    run(ninja,'-C',b,'-j',args.jobs,'xournalpp','xournalpp-wrapper','po/zh_CN.gmo')
    run(sys.executable,'-I','-B',source/'windows-setup/make_personal.py','--source',source,'--build',b,
        '--runtime',rt,'--makensis',nsis,'--scratch',root/'scratch',
        '--output',root/'Xournal++-Personal-Rebuilt-x64.exe')
if __name__=='__main__':main()
