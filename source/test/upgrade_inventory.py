"""Check supported upgrade paths without running Windows setup or changing the registry."""
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest

SETUP = Path(__file__).resolve().parents[1] / 'windows-setup'
sys.path.insert(0, str(SETUP))
import upgrade


class UpgradeHistoryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sources = upgrade.load_sources(SETUP / 'previous.json')
        nsis = (SETUP / 'xournalpp.nsi').read_text('utf-8-sig')
        cls.target = re.search(r'^!define VER "(v[0-9.]+)"', nsis, re.M)[1]

    def test_every_published_patch_is_supported(self):
        changelog = (SETUP.parents[1] / 'CHANGELOG.md').read_text('utf-8-sig')
        upgrade.check_coverage(self.sources, self.target, changelog)
        for old in self.sources:
            incomplete = self.sources.copy()
            del incomplete[old]
            with self.assertRaises(ValueError):
                upgrade.check_coverage(incomplete, self.target, changelog)
        major, minor, patch = upgrade._version(self.target)
        for index in range(patch):
            self.assertIn(f'v{major}.{minor}.{index}', self.sources)
        self.assertNotIn(self.target, self.sources)

    def test_installation_must_match_one_complete_release(self):
        # Use a reference payload to check the exact Before set, including
        # legacy optional presets and paths removed since the old installation.
        fixture = upgrade._index(self.sources['v1.0.8']['files'].items())
        fixture.pop('uninstall.exe')
        for version, spec in self.sources.items():
            with self.subTest(version=version):
                content = upgrade._inventory(spec, fixture, self.target, 1)
                header, *entries = content.splitlines()
                self.assertEqual(header.split('\t')[3:5], [version, self.target])
                rows = [r.split('\t') for r in entries]
                before = {name.replace('\\', '/'): old for old, _, name in rows if old != '-'}
                self.assertEqual(before, spec['files'])
                self.assertEqual(len(rows), len({name.casefold() for _, _, name in rows}))
                with self.assertRaises(ValueError):
                    upgrade._inventory(spec, fixture, version, 1)
        with self.assertRaises(ValueError):
            upgrade._inventory(self.sources['v1.0.8'], fixture, 'v1.0.6', 1)

    def test_wrong_delta_or_base_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder) / 'previous.json'
            base.write_bytes((SETUP / base.name).read_bytes())
            path = base.with_name('upgrade-history.json')
            data = json.loads((SETUP / path.name).read_text('utf-8'))
            data['releases']['v1.0.6']['changes']['bin/xournalpp.exe'] = '0' * 64
            path.write_text(json.dumps(data))
            with self.assertRaises(ValueError):
                upgrade.load_sources(base)
            data['base'] = 'v0.0.0'
            path.write_text(json.dumps(data))
            with self.assertRaises(ValueError):
                upgrade.load_sources(base)


if __name__ == '__main__':
    unittest.main()
