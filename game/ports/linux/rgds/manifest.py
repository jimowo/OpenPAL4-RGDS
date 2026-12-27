"""Write a private transfer manifest for a user-supplied Steam installation."""
from pathlib import Path
import hashlib, sys
base = Path(sys.argv[1])
files = sorted(p for p in (base/'gamedata').rglob('*') if p.is_file())
if not files:
    raise SystemExit('No game files')
with Path(sys.argv[2]).open('w',encoding='utf8',newline='\n') as out:
    for path in files:
        with path.open('rb') as src:
            digest = hashlib.file_digest(src,'sha256').hexdigest()
        print(digest, path.relative_to(base).as_posix(), sep='  ', file=out)
print(len(files), 'files')
