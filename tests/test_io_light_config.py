import importlib.util
import json
import copy
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("generate_io_header", ROOT / "scripts" / "generate_io_header.py")
generator = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(generator)


class GPIOConfigurationTest(unittest.TestCase):
    def test_explicit_gpio_light_and_rejected_expander(self):
        definitions = json.loads((ROOT / "src" / "user" / "io_definitions.json").read_text(encoding="utf-8"))
        start = definitions["outputs"][0]
        self.assertTrue(start["light"])
        errors = []
        generator.validate_outputs(definitions["outputs"], errors)
        self.assertEqual(errors, [])
        start["board"] = "IO"
        generator.validate_outputs(definitions["outputs"], errors)
        self.assertTrue(any("only RASPI outputs" in error for error in errors))
        start["light"] = "true"
        errors = []
        generator.validate_outputs(definitions["outputs"], errors)
        self.assertTrue(any("must be bool" in error for error in errors))

    def test_led_color_groups_and_physical_mapping(self):
        definitions = json.loads((ROOT / "src" / "user" / "io_definitions.json").read_text(encoding="utf-8"))
        outputs = definitions["outputs"]
        leds = [output for output in outputs if output["board"] == "LED"]
        for output, color in zip(leds[:3], ("blue", "red", "green")):
            output["color"] = color
            output["rgbGroup"] = True
        errors = []
        generator.validate_outputs(outputs, errors)
        self.assertEqual(errors, [])
        for mutate in (
            lambda group: group[2].update(pin=8),
            lambda group: group[2].update(boardIdx=1),
            lambda group: group[2].update(color="red"),
            lambda group: group[2].update(rgbGroup=False),
            lambda group: group[2].update(pin=group[0]["pin"]),
        ):
            variant = copy.deepcopy(outputs)
            group = [output for output in variant if output["board"] == "LED"]
            mutate(group)
            errors = []
            generator.validate_outputs(variant, errors)
            self.assertTrue(errors)


if __name__ == "__main__":
    unittest.main()
