"""Check the Chinese template, literal Win32 UI calls and placeholder parity."""
from pathlib import Path
import ast
import re

root = Path(__file__).resolve().parents[1]

def phrases(name):
    result = {}
    for line in (root / 'lang' / (name + '.txt')).read_text(encoding='utf-8-sig').splitlines():
        if not line.strip() or line.lstrip().startswith(('#', '@')) or ' = ' not in line:
            continue
        key, value = (part.strip() for part in line.split(' = ', 1))
        if key in result and value != result[key]:
            raise ValueError(f'Conflicting translations for {key}')
        result[key] = value
    return result

zh = phrases('zh-CN')
template = phrases('_template')
literal = r'L"(?:[^"\\]|\\.)*"'
calls = re.compile(r'\bTF?\(\s*((?:' + literal + r'\s*)+)(?=[,)])')
keys = set()
for path in (root / 'src').glob('*.cpp'):
    if path.name.startswith('update_'):
        continue
    for group in calls.findall(path.read_text(encoding='utf-8-sig')):
        keys.add(''.join(ast.literal_eval(token[1:]) for token in re.findall(literal, group)))
missing = (template.keys() | keys) - zh.keys()
if missing:
    raise ValueError(sorted(missing))
for key, value in zh.items():
    if not value or sorted(re.findall(r'{\w+}',key)) != sorted(re.findall(r'{\w+}',value)):
        raise ValueError(key)
print(f'zh-CN OK: {len(template)} template keys, {len(keys)} literal UI keys, {len(zh)} translations')
