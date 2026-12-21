"""
Regenerate the patches in patch/ from the edited tree in src/.

Usage:
    python make_patch.py                 all components
    python make_patch.py SMESH Kernel    only these

Every upstream file under src/<component> that differs from upstream gets one
patch, patch/<component>/<path of the file>.patch. Patches of files that no
longer differ are deleted. Files that exist only in src/ are ignored: new
files belong in extra/ and are listed in the overlay of prepare.py.

src/ must be the output of a complete run of prepare.py for the current
sources.json. A patch that did not apply in that run is never deleted: make
its change again under src/ first, or delete the patch by hand.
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


def make_patches(name, upstream, failed):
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
    stale = [path for path in directory.rglob('*.patch')
             if path.relative_to(directory).as_posix() not in patches]

    # A patch that did not apply leaves its file as it is upstream. That is
    # not a reason to delete the patch.
    lost = [path.relative_to(prepare.ROOT).as_posix() for path in stale]
    lost = [path for path in lost if path in failed]
    if lost:
        sys.exit('These patches did not apply in prepare.py and their files '
                 'under src/ are unchanged:\n  {}\nMake the change of each '
                 'again, or delete the patch if it is no longer needed.'
                 .format('\n  '.join(lost)))

    for path in stale:
        path.unlink()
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
    failed = prepare.failed_patches()
    upstream = prepare.upstream_sources()
    for name in names:
        make_patches(name, upstream, failed)


if __name__ == '__main__':
    main()
