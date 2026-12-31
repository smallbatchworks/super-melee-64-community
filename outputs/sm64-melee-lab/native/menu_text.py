"""Compile host menu and dialog strings with the host's own character map."""
import ast
from pathlib import Path
import re
import sys

STRING = r'"(?:\\.|[^"\\])*"'
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|' + STRING +
                   r'|(?<!\w)(_{1,2})\(\s*((?:' + STRING + r'\s*)+)\)', re.S)


def convert(mapping, source):
    table = {}
    for line in mapping.splitlines():
        if line.lstrip().startswith("'"):
            key, values = line.split(" = ", 1)
            table[ast.literal_eval(key.strip())] = ''.join(
                f'0x{int(v, 16):02X},' for v in re.findall(r'0x[\da-fA-F]+', values.split('#')[0]))

    def encode(match):
        if not match[1]:
            return match[0]
        out = []
        for literal in re.findall(STRING, match[2]):
            text = ast.literal_eval(literal)
            i = 0
            while i < len(text):
                for size in ((1,) if match[1] == '__' else (3, 2, 1)):
                    token = text[i:i+size]
                    if token in table:
                        out.append(table[token])
                        i += len(token)
                        break
                else:
                    raise ValueError(f'Unmapped character {text[i]!r} in {literal}')
        return ''.join(out) + '0xFF'

    return TOKEN.sub(encode, source)


if __name__ == '__main__':
    mapping, src, dest = sys.argv[1:]
    data = sys.stdin.buffer.read() if src == '-' else Path(src).read_bytes()
    Path(dest).write_bytes(convert(Path(mapping).read_text(encoding='utf8'), data.decode('utf8')).encode())
