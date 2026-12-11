"""Bundle modular Einstein Chess sources into one C++17 Botzone submission file."""

import argparse
import re
import sys
from pathlib import Path

SOURCE_ORDER = (
    "include/einstein/types.h",
    "include/einstein/rules.h",
    "include/einstein/evaluation.h",
    "include/einstein/ai.h",
    "adapters/botzone/protocol.h",
    "src/core/rules.cpp",
    "src/ai/evaluation.cpp",
    "src/ai/ai.cpp",
    "adapters/botzone/protocol.cpp",
    "adapters/botzone/main.cpp",
)

STRIP_LINE_RE = re.compile(
    r'^\s*(?:#\s*pragma\s+once\b|#\s*include\s+"(?:einstein/[^"]+|protocol\.h)")\s*$'
)


CHARCONV_INCLUDE = "#include <charconv>"
CHARCONV_INCLUDE_COMPAT = """\
#ifndef _BOTZONE_ONLINE
#include <charconv>
#endif"""

FROM_CHARS_CALL = "    const auto [end, error] = std::from_chars(first, last, value);"
FROM_CHARS_COMPAT = """\
#ifndef _BOTZONE_ONLINE
    const auto [end, error] = std::from_chars(first, last, value);
#else
    const char* end = first;
    std::errc error{};
    while (end != last && *end >= '0' && *end <= '9') {
        const auto digit = static_cast<Int>(*end - '0');
        constexpr Int maxValue = std::numeric_limits<Int>::max();
        if (value > (maxValue - digit) / static_cast<Int>(10)) {
            error = std::errc::result_out_of_range;
            break;
        }
        value = static_cast<Int>(value * static_cast<Int>(10) + digit);
        ++end;
    }
    if (error == std::errc{} && end == first) {
        error = std::errc::invalid_argument;
    }
#endif"""


def replace_exact_line(source_text: str, rel_path: str, target_line: str, replacement_block: str) -> str:
    """Replace a unique line with a multi-line compat block while preserving #line numbering."""
    lines = source_text.splitlines()
    matches = [idx for idx, line in enumerate(lines) if line == target_line]
    if len(matches) != 1:
        raise ValueError(
            f"Expected exactly 1 occurrence of '{target_line}' in {rel_path}, found {len(matches)}"
        )
    idx = matches[0]
    next_orig_line = idx + 2  # 1-based line number of the line immediately after target_line
    lines[idx : idx + 1] = replacement_block.splitlines() + [f'#line {next_orig_line} "{rel_path}"']
    return "\n".join(lines) + "\n"


def add_charconv_compat(source_text: str, rel_path: str) -> str:
    """Guard <charconv> for older Botzone GCC 7 toolchains without altering local sources."""
    # Replace bottom-to-top so original 1-based line indices stay exact for #line directives.
    updated = replace_exact_line(source_text, rel_path, FROM_CHARS_CALL, FROM_CHARS_COMPAT)
    updated = replace_exact_line(updated, rel_path, CHARCONV_INCLUDE, CHARCONV_INCLUDE_COMPAT)
    return updated


def strip_local_directives(source_text: str) -> str:
    """Replace local header guards/includes with blank lines to keep #line accurate."""
    lines = source_text.splitlines()
    kept = ["" if STRIP_LINE_RE.match(line) else line for line in lines]
    return "\n".join(kept).rstrip() + "\n"


def bundle(root: Path) -> str:
    """Concatenate Botzone runtime sources in dependency order."""
    parts = []
    for rel_path in SOURCE_ORDER:
        full_path = root / rel_path
        if not full_path.is_file():
            raise FileNotFoundError(f"Missing required source file: {full_path}")
        body = strip_local_directives(full_path.read_text(encoding="utf-8"))
        if rel_path == "src/ai/ai.cpp":
            body = add_charconv_compat(body, rel_path)
        parts.append(f'#line 1 "{rel_path}"\n{body}')
    return "\n".join(parts)


def main() -> int:
    default_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--root",
        type=Path,
        default=default_root,
        help="Repository root directory",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=default_root / "build/bot/botzone_submit.cpp",
        help="Destination single-file C++ path",
    )
    args = parser.parse_args()

    root = args.root.resolve()
    output_path = args.output if args.output.is_absolute() else (Path.cwd() / args.output)
    bundled = bundle(root)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(bundled, encoding="utf-8")
    line_count = len(bundled.splitlines())
    print(
        f"Bundled {len(SOURCE_ORDER)} files -> {output_path} "
        f"({line_count} lines, {len(bundled.encode('utf-8'))} bytes)"
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except OSError as exc:
        sys.exit(str(exc))
