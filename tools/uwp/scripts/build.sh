#!/usr/bin/env python3
"""Linux clang-cl driver for the host and the five Mono static libraries."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import sys

split = sys.argv.index('--')
parser = argparse.ArgumentParser()
parser.add_argument('--uwp', action='store_true', required=True)
parser.add_argument('--static-lib', action='store_true')
parser.add_argument('--out', required=True)
parser.add_argument('--jobs', type=int, default=2)
parser.add_argument('-I', action='append', default=[])
parser.add_argument('--link-arg', action='append', default=[])
parser.add_argument('sources', nargs='+')
opts = parser.parse_intermixed_args(sys.argv[1:split])
flags = sys.argv[split+1:]
root = Path.home()/'.cache/uwp-crossbuild/xwin'
obj = Path(os.environ['UWP_OBJ_DIR'])
obj.mkdir(parents=True, exist_ok=True)
includes = [root/'crt/include'] + [root/'sdk/include'/p for p in ('ucrt','shared','um','winrt','cppwinrt')]
common = ['clang-cl', '--target=x86_64-pc-windows-msvc', '/c', '/nologo', '/bigobj',
          '/utf-8', '/DWINAPI_FAMILY=WINAPI_FAMILY_APP', '/D_WIN32_WINNT=0x0A00',
          '/DWINVER=0x0A00', '/D_WIN32', '/D_WIN64']
common += ['/I'+p for p in opts.I] + ['-imsvc'+str(p) for p in includes] + flags

def compile_one(pair):
    index, source = pair
    dest = obj/f'{Path(source).stem}.{index}.obj'
    std = ['/std:c++20', '/Zc:__cplusplus'] if source.endswith('.cpp') else []
    subprocess.run(common + std + ['/Fo'+str(dest), '--', source], check=True)
    return str(dest)

with ThreadPoolExecutor(opts.jobs) as pool:
    objects = list(pool.map(compile_one, enumerate(dict.fromkeys(opts.sources))))
if opts.static_lib:
    subprocess.run(['llvm-lib','/out:'+opts.out]+objects, check=True)
else:
    libs = [root/p for p in ('crt/lib/x86_64','sdk/lib/ucrt/x86_64','sdk/lib/um/x86_64')]
    subprocess.run(['lld-link','/machine:x64','/appcontainer','/subsystem:windows','/dynamicbase',
                    '/nxcompat','/opt:ref','/out:'+opts.out]+['/libpath:'+str(p) for p in libs]
                   +objects+opts.link_arg+['windowsapp.lib','runtimeobject.lib','uuid.lib'], check=True)
