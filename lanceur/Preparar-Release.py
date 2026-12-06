"""Build the allowlisted updater assets without copying local accounts or game files."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile
from community_update import FILES, REPOSITORY

parser = argparse.ArgumentParser()
parser.add_argument('version', type=int)
parser.add_argument('payload', type=Path, help='Directory containing the five compiled release files')
parser.add_argument('output', type=Path)
args = parser.parse_args()
if args.version < 1:
    parser.error('Version must be positive')
args.output.mkdir(parents=True, exist_ok=True)
bundle = args.output / 'community-update.zip'
with zipfile.ZipFile(bundle, 'w', zipfile.ZIP_DEFLATED, compresslevel=5) as package:
    for name in sorted(FILES):
        package.write(args.payload / name, name)
data = bundle.read_bytes()
manifest = dict(repository=REPOSITORY, version=args.version, sha256=hashlib.sha256(data).hexdigest(), bytes=len(data))
(args.output/'community-update.json').write_bytes(json.dumps(manifest, sort_keys=True).encode('ascii') + b'\n')
