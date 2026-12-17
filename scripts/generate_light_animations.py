#!/usr/bin/env python3
"""Generate chain-local light animation and preset definitions."""

import json
import re
import sys
from pathlib import Path

from generate_neopixel_header import (
    ConfigurationError, cpp_string, normalize as normalize_neopixels, unique_object,
)
from generate_io_header import validate_outputs

ROOT = Path(__file__).resolve().parent.parent
ARGB = re.compile(r"#[0-9a-fA-F]{8}\Z")
IDENTIFIER = re.compile(r"[A-Za-z][A-Za-z0-9_]*\Z")
LOOPS = {"once": "Once", "loop": "Loop", "pingpong": "PingPong",
         "pingpong_loop": "PingPongLoop"}


def load_json(path, optional=False):
    try:
        source = path.read_bytes()
    except FileNotFoundError:
        if optional:
            return {}, None
        raise
    return json.loads(source.decode("utf-8"), object_pairs_hook=unique_object), source


def chain_ids(io_data, neo_data):
    if not isinstance(io_data, dict):
        raise ConfigurationError("I/O definitions must be an object")
    outputs = io_data.get("outputs")
    if not isinstance(outputs, list):
        raise ConfigurationError("I/O definitions must contain an outputs array")
    result = {"GPIO": {}, "LED": {}}
    for output in outputs:
        if not isinstance(output, dict):
            raise ConfigurationError("I/O output must be an object")
        chain = "LED" if output.get("board") == "LED" else (
            "GPIO" if output.get("board") == "RASPI" and output.get("light") is True else None)
        if chain:
            symbol = output.get("id")
            if not isinstance(symbol, str) or symbol in result[chain]:
                raise ConfigurationError(f"invalid or duplicate {chain} output ID {symbol!r}")
            result[chain][symbol] = len(result[chain])
    for index, (_, _, pixels) in enumerate(normalize_neopixels(neo_data)):
        result[f"NEO{index}"] = {pixel[0]: ordinal for ordinal, pixel in enumerate(pixels)}
    return result


def values_for_chain(values, ids, context):
    if not isinstance(values, list) or not values:
        raise ConfigurationError(f"{context}: values must be a nonempty array")
    result = {}
    for item in values:
        if not isinstance(item, dict) or set(item) != {"id", "argb"}:
            raise ConfigurationError(f"{context}: each value must contain id and argb")
        identifier = item["id"]
        if isinstance(identifier, str):
            if identifier not in ids:
                raise ConfigurationError(f"{context}: unknown light ID {identifier!r}")
            ordinal = ids[identifier]
        elif type(identifier) is int and 0 <= identifier < len(ids):
            ordinal = identifier
        else:
            raise ConfigurationError(f"{context}: invalid light ID {identifier!r}")
        if ordinal in result:
            raise ConfigurationError(f"{context}: duplicate light ID {identifier!r}")
        argb = item["argb"]
        if not isinstance(argb, str) or not ARGB.fullmatch(argb):
            raise ConfigurationError(f"{context}: argb must be #AARRGGBB")
        result[ordinal] = int(argb[1:], 16)
    return sorted(result.items())


def normalize(data, chains, led_group_members=None):
    if not isinstance(data, dict) or set(data) - {"animations", "presets"}:
        raise ConfigurationError("top level must contain only animations and presets")
    result = {"animations": [], "presets": []}
    seen = set()
    led_group_members = led_group_members or {}

    def validate_groups(values, context):
        used = set()
        for ordinal, _ in values:
            start = led_group_members.get(ordinal)
            if start is not None and start != ordinal:
                raise ConfigurationError(f"{context}: RGB group must be addressed by its first LED")
            targets = range(start, start + 3) if start is not None else (ordinal,)
            for target in targets:
                if target in used:
                    raise ConfigurationError(f"{context}: overlapping RGB group participants")
                used.add(target)

    for kind in result:
        definitions = data.get(kind, [])
        if not isinstance(definitions, list):
            raise ConfigurationError(f"{kind} must be an array")
        for definition in definitions:
            fields = {"id", "name", "chain", "loop", "steps"} if kind == "animations" else {
                "id", "name", "chain", "values"}
            optional = set() if kind == "animations" else {"mode", "defaultArgb"}
            if (not isinstance(definition, dict) or not fields <= set(definition) or
                    set(definition) - fields - optional):
                raise ConfigurationError(f"{kind}: definition must contain {', '.join(sorted(fields))}")
            identifier, name, chain = (definition[key] for key in ("id", "name", "chain"))
            if not isinstance(identifier, str) or not IDENTIFIER.fullmatch(identifier):
                raise ConfigurationError(f"{kind}: invalid ID {identifier!r}")
            if identifier in seen:
                raise ConfigurationError(f"duplicate definition ID {identifier!r}")
            seen.add(identifier)
            if not isinstance(name, str) or not name or "\x00" in name:
                raise ConfigurationError(f"{identifier}: name must be a nonempty string")
            if not isinstance(chain, str) or (chain not in chains and not (kind == "presets" and chain == "ALL")):
                raise ConfigurationError(f"{identifier}: unknown chain {chain!r}")
            normalized = {"id": identifier, "name": name, "chain": chain}
            if kind == "presets":
                mode = definition.get("mode", identifier)
                if not isinstance(mode, str) or not IDENTIFIER.fullmatch(mode):
                    raise ConfigurationError(f"{identifier}: invalid mode {mode!r}")
                default = definition.get("defaultArgb")
                if default is not None and (not isinstance(default, str) or not ARGB.fullmatch(default)):
                    raise ConfigurationError(f"{identifier}: defaultArgb must be #AARRGGBB")
                values = definition["values"]
                if not isinstance(values, list) or (chain == "ALL" and values):
                    raise ConfigurationError(f"{identifier}: ALL presets cannot have individual values")
                if not values and default is None:
                    raise ConfigurationError(f"{identifier}: preset needs values or defaultArgb")
                normalized["mode"] = mode
                normalized["default"] = None if default is None else int(default[1:], 16)
                normalized["values"] = values_for_chain(values, chains[chain], identifier) if values else []
                if chain == "LED":
                    validate_groups(normalized["values"], identifier)
            else:
                loop = definition["loop"]
                if not isinstance(loop, str) or loop not in LOOPS:
                    raise ConfigurationError(f"{identifier}: invalid loop mode {loop!r}")
                steps = definition["steps"]
                if not isinstance(steps, list) or not steps:
                    raise ConfigurationError(f"{identifier}: steps must be a nonempty array")
                normalized["loop"] = LOOPS[loop]
                normalized["steps"] = []
                participants = None
                for index, step in enumerate(steps):
                    context = f"{identifier} step {index}"
                    if not isinstance(step, dict) or set(step) != {"durationMs", "values"}:
                        raise ConfigurationError(f"{context}: expected durationMs and values")
                    duration = step["durationMs"]
                    if type(duration) is not int or not 1 <= duration <= 0xffffffff:
                        raise ConfigurationError(f"{context}: durationMs must be 1..4294967295")
                    values = values_for_chain(step["values"], chains[chain], context)
                    if chain == "LED":
                        validate_groups(values, context)
                    ids = [value[0] for value in values]
                    if participants is not None and participants != ids:
                        raise ConfigurationError(f"{context}: inconsistent participant IDs")
                    participants = ids
                    normalized["steps"].append((duration, values))
            result[kind].append(normalized)
    return result


def render(definitions, source, io_source):
    lines = [
        "// Generated by scripts/generate_light_animations.py; do not edit.",
        "#ifndef LIGHT_ANIMATIONS_GENERATED_H",
        "#define LIGHT_ANIMATIONS_GENERATED_H",
        '#include "PBLighting.h"',
        "struct PBGeneratedLightValue { unsigned int id; uint32_t argb; };",
        "struct PBGeneratedLightStep { uint32_t durationMs; const PBGeneratedLightValue* values; unsigned int count; };",
        "struct PBGeneratedLightAnimation { const char* id; const char* name; const char* chain; PBLightLoopMode loop; const PBGeneratedLightStep* steps; unsigned int count; };",
        "struct PBGeneratedLightPreset { const char* id; const char* name; const char* chain; const char* mode; bool hasDefault; uint32_t defaultArgb; const PBGeneratedLightValue* values; unsigned int count; };",
        f"constexpr bool g_LightAnimationsConfigPresent = {str(source is not None).lower()};",
        f"constexpr unsigned int g_LightAnimationsConfigSize = {len(source or b'')};",
        "constexpr unsigned char g_LightAnimationsConfigBytes[] = {" +
        ", ".join(str(byte) for byte in (source or b"\0")) + "};",
        f"constexpr unsigned int g_LightAnimationsIOSize = {len(io_source)};",
        "constexpr unsigned char g_LightAnimationsIOBytes[] = {" +
        ", ".join(str(byte) for byte in (io_source or b"\0")) + "};",
    ]
    for index, animation in enumerate(definitions["animations"]):
        for step, (_, values) in enumerate(animation["steps"]):
            entries = ", ".join(f"{{{ordinal}, 0x{argb:08x}u}}" for ordinal, argb in values)
            lines.append(f"constexpr PBGeneratedLightValue g_LightAnim{index}Values{step}[] = {{{entries}}};")
        lines.append(f"constexpr PBGeneratedLightStep g_LightAnim{index}Steps[] = {{")
        for step, (duration, values) in enumerate(animation["steps"]):
            lines.append(f"    {{{duration}u, g_LightAnim{index}Values{step}, {len(values)}}},")
        lines.append("};")
    for index, preset in enumerate(definitions["presets"]):
        entries = ", ".join(f"{{{ordinal}, 0x{argb:08x}u}}" for ordinal, argb in preset["values"])
        lines.append(f"constexpr PBGeneratedLightValue g_LightPreset{index}Values[] = {{{entries or '{0, 0}'}}};")
    lines.append("constexpr PBGeneratedLightAnimation g_LightAnimations[] = {")
    for index, animation in enumerate(definitions["animations"]):
        lines.append(f'    {{{cpp_string(animation["id"])}, {cpp_string(animation["name"])}, '
                     f'{cpp_string(animation["chain"])}, PBLightLoopMode::{animation["loop"]}, '
                     f'g_LightAnim{index}Steps, {len(animation["steps"])}}},')
    if not definitions["animations"]:
        lines.append("    {nullptr, nullptr, nullptr, PBLightLoopMode::Once, nullptr, 0},")
    lines.append("};")
    lines.append(f'constexpr unsigned int g_LightAnimationCount = {len(definitions["animations"])};')
    lines.append("constexpr PBGeneratedLightPreset g_LightPresets[] = {")
    for index, preset in enumerate(definitions["presets"]):
        lines.append(f'    {{{cpp_string(preset["id"])}, {cpp_string(preset["name"])}, '
                     f'{cpp_string(preset["chain"])}, {cpp_string(preset["mode"])}, '
                     f'{str(preset["default"] is not None).lower()}, '
                     f'0x{(preset["default"] or 0):08x}u, g_LightPreset{index}Values, '
                     f'{len(preset["values"])}}},')
    if not definitions["presets"]:
        lines.append("    {nullptr, nullptr, nullptr, nullptr, false, 0, nullptr, 0},")
    lines.extend(["};", f'constexpr unsigned int g_LightPresetCount = {len(definitions["presets"])};',
                  "#endif", ""])
    return "\n".join(lines)


def main():
    if len(sys.argv) > 5:
        print("Usage: generate_light_animations.py [animations] [header] [io] [neopixels]", file=sys.stderr)
        return 2
    args = sys.argv[1:]
    paths = [ROOT / "src" / "user" / "light_animations.json",
             ROOT / "src" / "system" / "light_animations_generated.h",
             ROOT / "src" / "user" / "io_definitions.json",
             ROOT / "src" / "user" / "neopixels.json"]
    for index, arg in enumerate(args):
        paths[index] = Path(arg)
    config, output, io, neo = paths
    try:
        data, source = load_json(config, optional=True)
        io_data, io_source = load_json(io)
        neo_data, _ = load_json(neo, optional=True)
        chains = chain_ids(io_data, neo_data)
        errors = []
        validate_outputs(io_data["outputs"], errors)
        if errors:
            raise ConfigurationError("; ".join(errors))
        groups = {}
        leds = [output for output in io_data["outputs"] if output.get("board") == "LED"]
        index = 0
        while index < len(leds):
            if leds[index].get("rgbGroup") is True:
                groups.update({index + offset: index for offset in range(3)})
                index += 3
            else:
                index += 1
        content = render(normalize(data, chains, groups), source, io_source)
        if not output.exists() or output.read_text(encoding="utf-8") != content:
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_text(content, encoding="utf-8", newline="\n")
        print(f"Light animations generated: {output}")
    except (OSError, UnicodeError, json.JSONDecodeError, ConfigurationError) as error:
        print(f"ERROR: light animation configuration: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
