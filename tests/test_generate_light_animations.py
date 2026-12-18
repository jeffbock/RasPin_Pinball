import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
SCRIPT = ROOT / "scripts" / "generate_light_animations.py"
SPEC = importlib.util.spec_from_file_location("generate_light_animations", SCRIPT)
generator = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(generator)


class LightAnimationsTest(unittest.TestCase):
    def setUp(self):
        self.chains = generator.chain_ids({"outputs": [
            {"id": "IDO_A", "board": "LED"},
            {"id": "IDO_B", "board": "LED"},
            {"id": "IDO_GPIO", "board": "RASPI", "light": True},
        ]}, {"chains": [{"index": 0, "length": 3}]})

    def animation(self):
        return {"id": "Chase", "name": "Chase", "chain": "NEO0", "loop": "loop",
                "steps": [
                    {"durationMs": 10, "values": [
                        {"id": "NP1_2", "argb": "#ff0000ff"},
                        {"id": "NP1_0", "argb": "#ffff0000"}]},
                    {"durationMs": 20, "values": [
                        {"id": 0, "argb": "#ff000000"},
                        {"id": 2, "argb": "#ffffffff"}]},
                ]}

    def test_orders_ids_and_preserves_partial_participants(self):
        definitions = generator.normalize({"animations": [self.animation()]}, self.chains)
        steps = definitions["animations"][0]["steps"]
        self.assertEqual([entry[0] for entry in steps[0][1]], [0, 2])
        self.assertEqual([entry[0] for entry in steps[1][1]], [0, 2])
        header = generator.render(definitions, b"{}", b"{}")
        self.assertIn("{0, 0xffff0000u}, {2, 0xff0000ffu}", header)
        self.assertIn("g_LightAnimationsConfigSize = 2", header)
        self.assertIn("g_LightAnimationsIOSize = 2", header)
        self.assertEqual(header, generator.render(definitions, b"{}", b"{}"))

    def test_rejects_bad_inputs(self):
        variants = []
        animation = self.animation()
        animation["steps"][1]["values"].pop()
        variants.append(animation)
        animation = self.animation()
        animation["steps"][0]["values"].append({"id": 2, "argb": "#ffffffff"})
        variants.append(animation)
        animation = self.animation()
        animation["steps"][0]["values"][0]["id"] = 3
        variants.append(animation)
        animation = self.animation()
        animation["steps"][0]["durationMs"] = 0
        variants.append(animation)
        animation = self.animation()
        animation["steps"][0]["values"][0]["argb"] = "#123456"
        variants.append(animation)
        for animation in variants:
            with self.subTest(animation=animation), self.assertRaises(generator.ConfigurationError):
                generator.normalize({"animations": [animation]}, self.chains)

    def test_presets_use_chain_local_ids(self):
        preset = {"id": "Mode", "name": "Mode", "chain": "LED", "values": [
            {"id": "IDO_B", "argb": "#ffffffff"},
            {"id": "IDO_A", "argb": "#ff000000"}]}
        result = generator.normalize({"presets": [preset]}, self.chains)
        self.assertEqual([item[0] for item in result["presets"][0]["values"]], [0, 1])
        self.assertEqual(result["presets"][0]["mode"], "Mode")
        global_preset = {"id": "default", "name": "Default", "mode": "Mode",
                         "chain": "ALL", "defaultArgb": "#ff000000", "values": []}
        result = generator.normalize({"presets": [global_preset]}, self.chains)
        self.assertEqual(result["presets"][0]["default"], 0xff000000)
        global_preset["values"] = [{"id": 0, "argb": "#ffffffff"}]
        with self.assertRaises(generator.ConfigurationError):
            generator.normalize({"presets": [global_preset]}, self.chains)

    def test_group_members_require_first_id(self):
        chains = {"LED": {"R": 0, "G": 1, "B": 2, "W": 3}}
        groups = {0: 0, 1: 0, 2: 0}
        preset = {"id": "Mode", "name": "Mode", "chain": "LED",
                  "values": [{"id": "R", "argb": "#ff123456"}]}
        generator.normalize({"presets": [preset]}, chains, groups)
        preset["values"][0]["id"] = "G"
        with self.assertRaises(generator.ConfigurationError):
            generator.normalize({"presets": [preset]}, chains, groups)

    def test_failed_generation_does_not_replace_header(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            (base / "animation.json").write_text('{"animations": [], "animations": []}', encoding="utf-8")
            (base / "io.json").write_text(json.dumps({"outputs": []}), encoding="utf-8")
            (base / "header.h").write_text("unchanged", encoding="utf-8")
            result = subprocess.run([sys.executable, str(SCRIPT), str(base / "animation.json"),
                                     str(base / "header.h"), str(base / "io.json"),
                                     str(base / "absent.json")],
                                    capture_output=True, text=True, check=False)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("duplicate JSON field", result.stderr)
            self.assertEqual((base / "header.h").read_text(encoding="utf-8"), "unchanged")


if __name__ == "__main__":
    unittest.main()
