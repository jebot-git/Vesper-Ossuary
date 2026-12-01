"""Populate a local source cache from the pinned CC0 artist downloads."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
from urllib.request import Request, urlopen
import zipfile


def populate(cache):
    sources = json.loads(Path(__file__).with_name('sources.json').read_text())['sources']
    for source in sources:
        folder = cache / source['slug']
        folder.mkdir(parents=True, exist_ok=True)
        for entry in source['files']:
            target = folder / entry['name']
            if not target.is_file() or hashlib.sha256(target.read_bytes()).hexdigest() != entry['sha256']:
                with tempfile.NamedTemporaryFile(dir=folder, delete=False) as tmp:
                    temp_path = Path(tmp.name)
                try:
                    request = Request(entry['url'], headers={'User-Agent':'Vesper-Ossuary asset importer'})
                    with urlopen(request, timeout=90) as response, temp_path.open('wb') as out:
                        shutil.copyfileobj(response, out)
                    if hashlib.sha256(temp_path.read_bytes()).hexdigest() != entry['sha256']:
                        raise ValueError(f'Source hash changed: {target.name}')
                    temp_path.replace(target)
                finally:
                    temp_path.unlink(missing_ok=True)
            if zipfile.is_zipfile(target):
                root = (folder / 'extracted' / target.name).resolve()
                with zipfile.ZipFile(target) as archive:
                    for member in archive.infolist():
                        path = (root / member.filename.replace('\\', '/')).resolve()
                        if not path.is_relative_to(root):
                            raise ValueError(f'Unexpected archive path in {target.name}')
                        if member.is_dir():
                            continue
                        path.parent.mkdir(parents=True, exist_ok=True)
                        with archive.open(member) as payload, path.open('wb') as out:
                            shutil.copyfileobj(payload, out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cache', type=Path)
    populate(parser.parse_args().cache)
