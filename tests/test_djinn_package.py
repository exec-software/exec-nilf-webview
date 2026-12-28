"""Check the Djinn source archive against the WebView Git index on Linux."""
import hashlib
from pathlib import Path
import subprocess
import tarfile


ROOT = Path(__file__).resolve().parents[1]
# Independent inventory: changes to the manifest need a matching review here.
INPUTS = ('CMakeLists.txt', 'LICENSE', 'version', 'djinn.nilf-webview.nildata',
          'framework-revision.txt', 'nil.package.nildata', 'native', 'src',
          'third_party', 'scripts', 'tests', 'examples')


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT, timeout=15)


def package(archive):
    subprocess.run(['sh', 'scripts/djinn.sh', 'package'], cwd=ROOT, timeout=90, check=True)
    return hashlib.sha256(archive.read_bytes()).hexdigest()


def main():
    version = (ROOT / 'version').read_text(encoding='utf-8').strip()
    prefix = f'nilf-webview-{version}'
    archive = ROOT / '.execute/djinn-void/packages' / f'{prefix}.tar.gz'
    first = package(archive)
    if package(archive) != first:
        raise AssertionError('Djinn packages differ between runs')

    expected = {}
    for entry in git('ls-files', '--stage', '-z', '--', *INPUTS).decode().split('\0'):
        if entry:
            metadata, name = entry.split('\t', 1)
            mode, blob, stage = metadata.split()
            if stage != '0' or mode not in ('100644', '100755'):
                raise AssertionError(f'Expected a regular indexed file: {name}')
            expected[f'{prefix}/{name}'] = (int(mode, 8) & 0o777, blob)
    with tarfile.open(archive, 'r:gz') as source:
        for member in source:
            if not member.isfile() or member.name not in expected:
                raise AssertionError(f'Unexpected or duplicate archive member: {member.name}')
            mode, blob = expected.pop(member.name)
            with source.extractfile(member) as stream:
                if member.mode != mode or stream.read() != git('cat-file', 'blob', blob):
                    raise AssertionError(f'Archive differs from index: {member.name}')
        if expected:
            raise AssertionError(f'Missing archive members: {sorted(expected)}')
        print(f'Verified {len(source.getmembers())} indexed files in both packages, SHA-256 {first}')


if __name__ == '__main__':
    main()
