"""Registration order tests. Uses a temporary directory, never the radio."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from installer.registration import next_fn_entry


class RegistrationTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)

    def register(self, name):
        path = self.directory / (name + '.app')
        key = 'k4' + name.split('-', 1)[1]
        path.write_text(f'/opt/k4-other/plugins/generic/lib{key}.so {key}\n')
        return path

    def test_left_to_right(self):
        self.assertEqual(next_fn_entry(self.directory).name, '10-dxcluster.app')
        for name in ('10-ft8', '20-pat', '30-invaders'):
            self.register(name)
        self.assertEqual(next_fn_entry(self.directory).name, '40-dxcluster.app')
        for name in ('90-another', '95-later', '99-zulu'):
            last = self.register(name)
            before = {p.name: p.read_bytes() for p in self.directory.iterdir()}
            selected = next_fn_entry(self.directory)
            self.assertGreater(selected.name, last.name)
            self.assertRegex(selected.name, r'^[0-9]{2}-[a-z0-9][a-z0-9-]{0,47}\.app$')
            self.assertEqual(before, {p.name: p.read_bytes() for p in self.directory.iterdir()})
        self.register('60-full')
        with self.assertRaisesRegex(RuntimeError, 'full'):
            next_fn_entry(self.directory)

    def test_duplicate(self):
        self.register('80-dxcluster')
        with self.assertRaisesRegex(RuntimeError, 'already registered'):
            next_fn_entry(self.directory)


if __name__ == '__main__':
    unittest.main()
