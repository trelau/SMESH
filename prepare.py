"""
Download the pinned upstream sources and assemble the patched source tree.

The version, URL and checksum of each upstream source are in sources.json.
Tarballs and their unpatched contents are cached in external/, and the tree
that CMake builds is written to src/. Both directories are generated and
neither is tracked by git.

Each directory under src/ is built from:
  1. directories copied from the upstream sources,
  2. the patches in patch/<name>/, one per patched upstream file, and
  3. files of this repository copied on top (the sources in extra/).

Only the upstream directories that the root CMakeLists.txt builds are copied.

To change an upstream file, edit it under src/ and run make_patch.py.

A patch that no longer applies does not stop the run: the other patches are
applied and the failed ones are listed at the end. Make their changes again
under src/, then run make_patch.py.

Needs only the Python standard library and git (for "git apply").
"""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent
CACHE = ROOT / 'external'
SRC = ROOT / 'src'
PATCH = ROOT / 'patch'

# Written when a run of prepare.py completes: the sources that src/ was made
# from and the patches that did not apply.
STATE = SRC / '.prepared'

# The directories of SALOME SMESH that are built.
SMESH_DIRECTORIES = ['SMDS', 'SMESHUtils', 'SMESHDS', 'Driver', 'DriverDAT',
                     'DriverGMF', 'DriverSTL', 'DriverUNV', 'Controls',
                     'SMESH', 'StdMeshers']

# One entry per generated directory under src/.
#   copy:     (source name in sources.json, directory in its tarball, destination)
#   upstream: patches shipped by an upstream source, applied before the
#             patches of this repository: (source name, file in its tarball)
#   overlay:  (file or directory in this repository, destination)
COMPONENTS = {
    'Netgen': {
        'copy': [('netgen', 'libsrc', 'libsrc'),
                 ('netgen', 'nglib', 'nglib')],
        'upstream': [('netgenplugin', 'src/NETGEN/netgen62ForSalome.patch')],
        'overlay': [('extra/Netgen/netgen_version.hpp',
                     'libsrc/include/netgen_version.hpp')],
    },
    'Kernel': {
        'copy': [('salome_bootstrap', '__RUN_SALOME__/Basics', 'src/Basics'),
                 ('salome_bootstrap', '__RUN_SALOME__/SALOMELocalTrace',
                  'src/SALOMELocalTrace'),
                 ('salome_bootstrap', '__RUN_SALOME__/Exception',
                  'src/Exception'),
                 ('kernel', 'src/Utils', 'src/Utils')],
    },
    'Geom': {
        'copy': [('geom', 'src/GEOMUtils', 'src/GEOMUtils')],
    },
    'SMESH': {
        'copy': [('smesh', 'src/' + directory, 'src/' + directory)
                 for directory in SMESH_DIRECTORIES],
        'overlay': [('extra/MeshVSLink', 'src/MeshVSLink')],
    },
    'NETGENPlugin': {
        'copy': [('netgenplugin', 'src/NETGENPlugin', 'src/NETGENPlugin')],
        'overlay': [('extra/NETGENPlugin/SALOMEDS_Tool.hxx',
                     'src/NETGENPlugin/SALOMEDS_Tool.hxx')],
    },
}


def sha256(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as stream:
        for block in iter(lambda: stream.read(1 << 20), b''):
            digest.update(block)
    return digest.hexdigest()


def fetch(name, source):
    """
    Return the cached tarball for a source, downloading it if it is missing
    or does not match its checksum.
    """
    tarball = CACHE / '{}-{}.tar.gz'.format(name, source['version'])
    if tarball.exists() and sha256(tarball) == source['sha256']:
        return tarball

    print('Downloading {} {}'.format(name, source['version']))
    CACHE.mkdir(exist_ok=True)
    partial = tarball.with_name(tarball.name + '.part')
    request = urllib.request.Request(source['url'],
                                     headers={'User-Agent': 'prepare.py'})
    with urllib.request.urlopen(request) as response, \
            open(partial, 'wb') as stream:
        shutil.copyfileobj(response, stream)

    actual = sha256(partial)
    if actual != source['sha256']:
        partial.unlink()
        sys.exit('Checksum mismatch for {}\n  url:      {}\n  expected: {}\n'
                 '  actual:   {}'.format(name, source['url'],
                                         source['sha256'], actual))
    os.replace(partial, tarball)
    return tarball


def extract(name, source, tarball, wanted):
    """
    Unpack the wanted directories of a tarball into external/<name> and return
    that directory. Nothing is done if it already holds them.
    """
    target = CACHE / name
    stamp = target / '.prepared'
    state = json.dumps([source['sha256'], sorted(wanted)])
    if stamp.exists() and stamp.read_text() == state:
        return target

    print('Extracting {} {}'.format(name, source['version']))
    if target.exists():
        shutil.rmtree(target)
    with tarfile.open(tarball) as archive:
        for member in archive:
            # Drop the top-level directory that release tarballs add.
            parts = Path(member.name).parts[1:]
            if not member.isfile() or '..' in parts:
                continue
            relative = '/'.join(parts)
            if not any(relative.startswith(prefix + '/') for prefix in wanted):
                continue
            path = target.joinpath(*parts)
            path.parent.mkdir(parents=True, exist_ok=True)
            with archive.extractfile(member) as data, \
                    open(path, 'wb') as stream:
                shutil.copyfileobj(data, stream)
    stamp.write_text(state)
    return target


def git(*args, cwd):
    """
    Run git as a plain diff and patch tool in a directory.
    """
    # Keep git from finding a repository above the directory, whether this
    # one or one that holds the temporary directory: inside a repository
    # "git apply" skips the files of a patch without an error. Turn off
    # line-ending conversion, so that files keep the line endings they have
    # upstream.
    cwd = Path(cwd).resolve()
    env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(cwd.parent))
    command = ['git', '-c', 'core.autocrlf=false'] + [str(arg) for arg in args]
    try:
        return subprocess.run(command, cwd=cwd, env=env, capture_output=True)
    except FileNotFoundError:
        sys.exit('git is required but was not found.')


def apply_patch(patch, dest):
    """
    Apply a patch in a directory. Return the error message of git if it does
    not apply, in which case nothing is changed.
    """
    result = git('apply', '-p1', patch, cwd=dest)
    if result.returncode != 0:
        error = result.stderr.decode(errors='replace').strip()
        return error or 'git apply failed'
    return None


def copy(source, target):
    if source.is_dir():
        shutil.copytree(source, target, dirs_exist_ok=True)
    else:
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)


def read_sources():
    return json.loads((ROOT / 'sources.json').read_text())


def upstream_sources():
    """
    Download and unpack every upstream source. Return a dictionary of the
    directories they were unpacked into, by source name.
    """
    sources = read_sources()

    # Work out which directories of each tarball are used.
    wanted = {name: set() for name in sources}
    for component in COMPONENTS.values():
        for name, directory, _ in component['copy']:
            wanted[name].add(directory)
        for name, patch in component.get('upstream', []):
            wanted[name].add(str(Path(patch).parent.as_posix()))

    return {name: extract(name, source, fetch(name, source), wanted[name])
            for name, source in sources.items()}


def assemble(name, dest, upstream, patched=True):
    """
    Build the tree of one component in dest. With patched=False the patches
    of this repository and the overlay are left out, which gives the tree
    that those patches are made against.

    Return the patches of this repository that did not apply, as paths
    relative to the repository.
    """
    component = COMPONENTS[name]
    if dest.exists():
        shutil.rmtree(dest)
    for source, directory, target in component['copy']:
        copy(upstream[source] / directory, dest / target)
    for source, patch in component.get('upstream', []):
        error = apply_patch(upstream[source] / patch, dest)
        if error:
            sys.exit('Failed to apply {} of {}\n{}'
                     .format(patch, source, error))
    if not patched:
        return []
    failed = []
    for patch in sorted((PATCH / name).rglob('*.patch')):
        error = apply_patch(patch, dest)
        if error:
            failed.append(patch.relative_to(ROOT).as_posix())
            print('Failed to apply {}\n{}'.format(failed[-1], error))
    for source, target in component.get('overlay', []):
        copy(ROOT / source, dest / target)
    return failed


def failed_patches():
    """
    Return the patches that did not apply in the last run of prepare.py. Exit
    if src/ is not what a complete run makes from the current sources.json.
    """
    try:
        state = json.loads(STATE.read_text())
    except (OSError, ValueError):
        state = None
    if not state or state['sources'] != read_sources():
        sys.exit('src/ is incomplete or was made from other sources. '
                 'Run prepare.py first.')
    return state['failed']


def main():
    # No state file while src/ is incomplete.
    if STATE.exists():
        STATE.unlink()
    upstream = upstream_sources()
    failed = []
    for name in COMPONENTS:
        print('Preparing src/{}'.format(name))
        failed += assemble(name, SRC / name, upstream)
    STATE.write_text(json.dumps({'sources': read_sources(), 'failed': failed},
                                indent=2))
    if failed:
        sys.exit('\n{} of the patches did not apply:\n  {}\n'
                 'The other patches were applied. Make the change of each '
                 'failed patch again in\nits file under src/, then run '
                 'make_patch.py.'.format(len(failed), '\n  '.join(failed)))


if __name__ == '__main__':
    main()
