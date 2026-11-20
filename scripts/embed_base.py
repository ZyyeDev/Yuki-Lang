import sys
from pathlib import Path

base_dir = Path(sys.argv[1])
out_header = Path(sys.argv[2])

lines = []
lines.append("""
#pragma once
#include <string>
#include <unordered_map>
namespace yuki {
inline const std::unordered_map<std::string, std::string>& base_files() {
static const std::unordered_map<std::string, std::string> files = {
""")

entries = []
for f in sorted(base_dir.rglob("*")):
    if f.is_file():
        content = f.read_text()
        while '")' in content:
            content = content.replace('")', '" )')
        rel = f.relative_to(base_dir).as_posix()
        entries.append(f'{{"{rel}", R"YUKI_RAW({content})YUKI_RAW"}}')

lines.append(",\n".join(entries))
lines.append("""
};
return files;
}
}
""")

out_header.write_text("\n".join(lines) + "\n")
