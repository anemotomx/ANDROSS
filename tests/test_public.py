"""Offline checks. No account, hardware, credentials or music files required."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import prepare
from indexer import generate, normal


class PublicBuild(unittest.TestCase):
    def test_demo_never_fetches_and_has_no_endpoint(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            with patch.object(prepare, "ROOT", root), patch.object(prepare, "fetch") as fetch, \
                    patch.object(prepare, "get_font", return_value="mock"), \
                    patch.object(sys, "argv", ["prepare.py"]), patch.object(prepare.subprocess, "run"), \
                    patch.object(prepare.shutil, "copyfile"):
                prepare.prepare()
                fetch.assert_not_called()
            sketch = root / "build" / "demo" / "Andross"
            header = (sketch / "local.h").read_text()
            for key in ("serverId", "host", "source", "moveId"):
                self.assertIn(f'{key}[]="";', header)
            catalog = (sketch / "catalog.cpp").read_text()
            for name, total in (("songs", 64), ("artists", 4), ("albums", 8), ("lists", 1)):
                self.assertIn(f"n{name}={total};", catalog)

    def test_validate_config(self):
        for host in ("127.0.0.1", "example.org", "203.0.113.2", "user:pass@host"):
            with self.assertRaises(ValueError):
                prepare.local_ip(host)
        for value in ('"bad', "", "a\nb", "../folder"):
            with self.assertRaises(ValueError):
                prepare.identifier(value)
        self.assertEqual(normal("Órbita Sur"), "orbita sur")

    def test_server_metadata(self):
        data = {"tracks": [dict(name="Demo", item_id="1", artists=[], album=None, provider_mappings=[
                    dict(provider_domain="filesystem_local", provider_instance="mock", item_id="sample.flac")])],
                "albums": [], "artists": [], "playlists": [dict(name="Demo", item_id=1)]}

        def api(command, **kwargs):
            if command == "providers":
                return [dict(domain="filesystem_local", instance_id="mock")]
            _, kind, action = command.split("/")
            return len(data[kind]) if action == "count" else data[kind]

        records, source = prepare.read_catalog(api)
        self.assertEqual(source, "mock")
        self.assertEqual(records["tracks"][0]["paths"], ["sample.flac"])
        with tempfile.TemporaryDirectory() as temp:
            generate(records, Path(temp))
            self.assertIn("sample.flac", (Path(temp) / "catalog.cpp").read_text())
        data["tracks"][0]["provider_mappings"].clear()
        with self.assertRaises(ValueError):
            prepare.read_catalog(api)


if __name__ == "__main__":
    unittest.main()
