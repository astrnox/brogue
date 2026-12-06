# -*- coding: utf-8 -*-
"""把 Brogue CE 中文版打包成单个 Windows exe。
流程：归档全部运行时文件 -> zlib 压缩 -> 编译为 RCDATA 资源 -> 与启动器链接。
"""
import os, struct, subprocess, sys, zlib, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PKG = os.path.join(ROOT, 'BrogueCE-zh-win64')
LAUNCHER = os.path.join(ROOT, 'launcher')
BUILD = os.path.join(LAUNCHER, 'build')
MINGW = 'C:/msys64/mingw64/bin'
CC = os.path.join(MINGW, 'gcc.exe')
WINDRES = os.path.join(MINGW, 'windres.exe')

SKIP = {'启动游戏.bat', '说明.txt'}
RES_ID = 101


def build_archive():
    entries = []
    for base, dirs, files in os.walk(PKG):
        dirs.sort()
        for f in sorted(files):
            if f in SKIP:
                continue
            full = os.path.join(base, f)
            rel = os.path.relpath(full, PKG).replace('\\', '/')
            with open(full, 'rb') as fh:
                data = fh.read()
            entries.append((rel, data))

    raw = bytearray()
    for rel, data in entries:
        name = rel.encode('utf-8')
        raw += struct.pack('<I', len(name)) + name
        raw += struct.pack('<I', len(data)) + data

    comp = zlib.compress(bytes(raw), 9)
    os.makedirs(BUILD, exist_ok=True)
    out = os.path.join(BUILD, 'payload.bin')
    with open(out, 'wb') as fh:
        fh.write(struct.pack('<I', len(raw)))
        fh.write(comp)
    print('archive: %d files, raw %.1f MB -> payload %.1f MB'
          % (len(entries), len(raw) / 1048576, (len(comp) + 4) / 1048576))
    return out


def write_rc(payload):
    rc = os.path.join(BUILD, 'payload.rc')
    # windres 在含非 ASCII 字符的路径下会失败，这里显式指定 include 目录。
    with open(rc, 'w', encoding='utf-8', newline='\r\n') as fh:
        fh.write('%d RCDATA "payload.bin"\n' % RES_ID)
    return rc


def run(cmd, cwd=None):
    # windres 需要调用 gcc 的预处理器，因此保证 MinGW bin 在 PATH 中。
    env = dict(os.environ)
    env['PATH'] = MINGW.replace('/', '\\') + ';' + env.get('PATH', '')
    r = subprocess.run(cmd, capture_output=True, text=True, errors='ignore', cwd=cwd, env=env)
    if r.returncode != 0:
        print('FAILED:', ' '.join(cmd))
        print(r.stdout[-4000:])
        print(r.stderr[-4000:])
        sys.exit(1)
    return r


def main():
    payload = build_archive()
    rc = write_rc(payload)

    # windres 与 gcc 都在含中文的路径下工作，改为把构建目录切到纯 ASCII 临时路径。
    work = os.path.join(os.environ.get('TEMP', 'C:/Temp'), 'brogue_single_build')
    os.makedirs(work, exist_ok=True)
    shutil.copy(payload, os.path.join(work, 'payload.bin'))
    shutil.copy(rc, os.path.join(work, 'payload.rc'))

    res = os.path.join(work, 'payload_res.o')
    run([WINDRES, 'payload.rc', '-O', 'coff', '-o', 'payload_res.o'], cwd=work)

    exe = os.path.join(ROOT, 'BrogueCE-zh-win64-single.exe')
    run([CC, '-O2', '-mwindows', '-o', 'brogue_single.exe',
         os.path.join(LAUNCHER, 'launcher.c'), 'payload_res.o',
         '-I' + os.path.join(MINGW, 'include'),
         '-L' + os.path.join(MINGW, 'lib'), '-lz',
         '-lmingw32', '-static-libgcc', '-static'], cwd=work)
    shutil.copy(os.path.join(work, 'brogue_single.exe'), exe)
    print('built:', exe, '%.1f MB' % (os.path.getsize(exe) / 1048576))


if __name__ == '__main__':
    main()
