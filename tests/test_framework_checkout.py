#!/usr/bin/env python3
"""Exercise framework checkout checks using only temporary local repositories."""
import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SCRIPTS = Path(__file__).resolve().parents[1] / 'scripts'
sys.path.insert(0, str(SCRIPTS))
SPEC = importlib.util.spec_from_file_location('ci_build', SCRIPTS / 'ci-build.py')
assert SPEC and SPEC.loader
DRIVER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(DRIVER)


def git(root, *args):
    return subprocess.check_output(
        ['git', '-C', str(root), '-c', 'user.name=Fixture', '-c', 'user.email=fixture',
         '-c', 'commit.gpgSign=false', *args], text=True, timeout=15).strip()


class FrameworkCheckout(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='framework checkout ')
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        git(self.root, 'init', '-q')
        git(self.root, 'commit', '--allow-empty', '-qm', 'flat framework')

    def add_unit(self):
        unit = self.root / 'nilcompiler'
        git(self.root, 'init', '-q', 'nilcompiler')
        git(unit, 'commit', '--allow-empty', '-qm', 'pinned compiler')
        (self.root / '.gitmodules').write_text(
            '[submodule "compiler"]\n\tpath = nilcompiler\n\turl = compiler\n', encoding='utf-8')
        git(self.root, 'add', '.gitmodules')
        git(self.root, 'update-index', '--add', '--cacheinfo', '160000', git(unit, 'rev-parse', 'HEAD'), 'nilcompiler')
        git(self.root, 'commit', '-qm', 'split framework')
        git(self.root, 'submodule', 'init', '--quiet')
        return unit

    def test_flat(self):
        self.assertEqual(DRIVER.framework_unit_count(self.root), 0)

    def test_pinned(self):
        self.add_unit()
        self.assertEqual(DRIVER.framework_unit_count(self.root), 1)

    def test_uninitialized(self):
        self.add_unit()
        clone = self.root / 'consumer'
        git(self.root, 'clone', '-q', '--no-recurse-submodules', '.', 'consumer')
        self.assertEqual(git(clone, 'status', '--porcelain'), '')
        with self.assertRaisesRegex(AssertionError, 'git submodule update'):
            DRIVER.framework_unit_count(clone)

    def test_wrong_commit(self):
        unit = self.add_unit()
        git(unit, 'commit', '--allow-empty', '-qm', 'different compiler')
        with self.assertRaisesRegex(AssertionError, 'pinned commits'):
            DRIVER.framework_unit_count(self.root)


if __name__ == '__main__':
    unittest.main()
