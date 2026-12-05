"""Collect the optional development toolchain after the runtime inventory."""
from pathlib import Path
import subprocess, shutil, os
root=Path('/devtools')
base_files=set(Path('/out/package-files.txt').read_text().splitlines())
packages=('gcc','g++','make','gdb','git','pkg-config','python3','binutils','cpp','libc6-dev','linux-libc-dev','libstdc++-12-dev','gcc-12','g++-12','cpp-12','libgcc-12-dev','libc-dev-bin','libgdbm6','libpython3-stdlib','python3-minimal','python3.11','python3.11-minimal','libpython3.11-stdlib','libpython3.11-minimal')
for package in packages:
    result=subprocess.run(['dpkg-query','-L',package],capture_output=True,text=True)
    if result.returncode: continue
    for line in result.stdout.splitlines():
        src=Path(line)
        if line in base_files or not (src.is_file() or src.is_symlink()) or line.startswith(('/usr/share/doc/','/usr/share/man/','/usr/share/info/')):continue
        dst=root/line.lstrip('/');dst.parent.mkdir(parents=True,exist_ok=True)
        if dst.exists() or dst.is_symlink():continue
        if src.is_symlink():dst.symlink_to(os.readlink(src))
        else:shutil.copy2(src,dst)
