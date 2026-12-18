import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "generate_neopixel_header.py"
SPEC = importlib.util.spec_from_file_location("generate_neopixel_header", SCRIPT)
generator = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(generator)


class NeoPixelDefinitionsTest(unittest.TestCase):
    def test_defaults_and_out_of_order_pixels(self):
        defaults = generator.normalize({})
        self.assertEqual([chain[0] for chain in defaults], [30, 1])
        self.assertEqual(defaults[0][2][0], ("NP1_0", "NP1_0", True, True))
        config = {"chains": [{"index": 0, "length": 3, "pixels": [
            {"index": 2, "id": "LAST", "name": "Last"},
            {"index": 0, "id": "FIRST", "name": "First"},
        ]}]}
        chains = generator.normalize(config)
        self.assertEqual([entry[0] for entry in chains[0][2]], ["FIRST", "NP1_1", "LAST"])
        self.assertEqual(generator.render(chains), generator.render(chains))
        self.assertIn("#define LAST 2", generator.render(chains))

    def test_invalid_configuration(self):
        invalid = [
            {"chains": [{"index": 0}, {"index": 0}]},
            {"chains": [{"index": 0, "length": True}]},
            {"chains": [{"index": 0, "length": 101}]},
            {"chains": [{"index": 0, "length": 1, "pixels": [{"index": 1}]}]},
            {"chains": [{"index": 0, "pixels": [{"index": 0, "id": "bad-id"}]}]},
            {"chains": [{"index": 0, "pixels": [{"index": 0, "id": "class"}]}]},
            {"chains": [{"index": 0, "pixels": [{"index": 0, "id": "IDO_STARTLED"}]}]},
            {"chains": [{"index": 0, "pixels": [{"index": 0, "id": "NP2_0"}]}]},
            {"chains": [{"index": 0, "pixels": [{"index": 0, "name": ""}]}]},
            {"chains": [{"index": 2}]},
        ]
        for data in invalid:
            with self.subTest(data=data), self.assertRaises(generator.ConfigurationError):
                generator.normalize(data)

    def test_invalid_file_does_not_replace_header(self):
        with tempfile.TemporaryDirectory() as directory:
            config = Path(directory) / "neopixels.json"
            header = Path(directory) / "output.h"
            header.write_text("unchanged", encoding="utf-8")
            config.write_text('{"chains": [], "chains": []}', encoding="utf-8")
            result = subprocess.run(
                [sys.executable, str(SCRIPT), str(config), str(header)],
                capture_output=True, text=True, check=False,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("duplicate JSON field", result.stderr)
            self.assertEqual(header.read_text(encoding="utf-8"), "unchanged")

    def test_generated_header_identifies_exact_source(self):
        chains = generator.normalize({})
        absent = generator.render(chains)
        present = generator.render(chains, b"{}")
        self.assertIn("g_NeoPixelConfigPresent = false", absent)
        self.assertIn("g_NeoPixelConfigPresent = true", present)
        self.assertIn("g_NeoPixelConfigSize = 2", present)
        self.assertIn("g_NeoPixelConfigBytes[] = {123, 125}", present)


if __name__ == "__main__":
    unittest.main()
