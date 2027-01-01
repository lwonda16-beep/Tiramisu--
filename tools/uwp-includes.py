"""Match Windows header casing on case-sensitive xwin splats."""
from pathlib import Path
import re

sdk = Path.home() / '.cache/uwp-crossbuild/xwin/sdk/include'
roots = [sdk / d for d in ('cppwinrt', 'winrt', 'shared', 'um', 'ucrt')]
index = {p.relative_to(d).as_posix().lower(): (d, p)
         for d in roots for p in d.rglob('*') if p.is_file()}
for base in (Path('src'), sdk / 'cppwinrt'):
    for file in base.rglob('*'):
        if file.suffix not in ('.cpp', '.c', '.hpp', '.h', '.inl'):
            continue
        for name in re.findall(r'^\s*#\s*include\s+<([\w./-]+)>', file.read_text(errors='ignore'), re.M):
            entry = index.get(name.lower())
            if not entry or '..' in Path(name).parts:
                continue
            d, src = entry
            dest = d / name
            if not dest.exists() and dest.parent.is_dir():
                dest.symlink_to(src.resolve())
print('C++/WinRT projection:', list((sdk/'cppwinrt/winrt').glob('*[Ss]torage.[Ss]treams.h')))
