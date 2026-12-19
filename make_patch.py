"""
Regenerate the patches in patch/ from the edited tree in src/.

Usage:
    python make_patch.py                 all components
    python make_patch.py SMESH Kernel    only these

Every upstream file under src/<component> that differs from upstream gets one
patch, patch/<component>/<path of the file>.patch. Patches of files that no
longer differ are deleted. Files that exist only in src/ are ignored: new
files belong in extra/ and are listed in the overlay of prepare.py.
"""
import sys
import tempfile
from pathlib import Path

import prepare


def diff(old, new, relative):
    """
    Return a patch that turns old into new, with paths relative to the
    component directory.
    """
    result = prepare.git('diff', '--no-index', '--no-color', old, new,
                         cwd=old.parent)
    start = result.stdout.find(b'\n@@')
    if result.returncode != 1 or start < 0:
        sys.exit('Cannot diff {}\n{}'.format(
            relative, result.stderr.decode(errors='replace')))
    header = 'diff --git a/{0} b/{0}\n--- a/{0}\n+++ b/{0}'.format(relative)
    return header.encode() + result.stdout[start:]


def make_patches(name, upstream):
    with tempfile.TemporaryDirectory() as temporary:
        base = Path(temporary) / name
        prepare.assemble(name, base, upstream, patched=False)

        patches = {}
        for old in sorted(path for path in base.rglob('*') if path.is_file()):
            relative = old.relative_to(base).as_posix()
            new = prepare.SRC / name / relative
            if not new.exists():
                sys.exit('{} is missing from src/{}. Run prepare.py first; '
                         'removing upstream files is not supported.'
                         .format(relative, name))
            if old.read_bytes() != new.read_bytes():
                patches[relative + '.patch'] = diff(old, new, relative)

    directory = prepare.PATCH / name
    for stale in directory.rglob('*.patch'):
        if stale.relative_to(directory).as_posix() not in patches:
            stale.unlink()
    for relative, content in patches.items():
        path = directory / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        if not path.exists() or path.read_bytes() != content:
            path.write_bytes(content)
    print('{}: {} patched files'.format(name, len(patches)))


def main():
    names = sys.argv[1:] or list(prepare.COMPONENTS)
    unknown = [name for name in names if name not in prepare.COMPONENTS]
    if unknown:
        sys.exit('Unknown component: {}'.format(', '.join(unknown)))
    upstream = prepare.upstream_sources()
    for name in names:
        make_patches(name, upstream)


if __name__ == '__main__':
    main()
