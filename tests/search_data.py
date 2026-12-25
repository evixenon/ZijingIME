"""Check the generated search tables against the pinned snapshots."""
from collections import defaultdict
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1] / 'data/search/build'


def rows(name):
    lines = (ROOT / (name + '.tsv')).read_text(encoding='utf-8').splitlines()
    assert len(lines) == len(set(lines))
    return [line.split('\t') for line in lines]


def codes(name, width):
    result = defaultdict(set)
    for char, code in rows(name):
        assert len(char) == 1 and re.fullmatch('[a-z]{%d}' % width, code)
        result[char].add(code)
    return dict(result)


chars = codes('characters', 4)
parts = codes('components', 2)
splits = rows('structures')
assert len(chars) == 41279 and sum(ord(c) > 0xffff for c in chars) == 14691
assert 'vizu' in chars['跖'] and dict(rows('readings'))['跖'] == 'zhí'
assert parts['石'] == {'ui', 'dj'} and parts['口'] == {'kz'}
for c in parts.keys() & chars.keys():
    assert parts[c] & {k[:2] for k in chars[c]}, c
for target, *seq in splits:
    assert len(target) == 1 and target != '□' and target not in seq
    assert len(seq) >= 2 and all(c in parts for c in seq)
assert len({row[0] for row in splits}) == 14500


def lookup(*keys):
    return {target for target, *seq in splits if len(seq) == len(keys)
            and all(k in parts[c] for k, c in zip(keys, seq))}


assert '跖' in lookup('zu', 'ui') and '跖' not in lookup('zu', 'u')
assert '吗' in lookup('kz', 'ma')
assert '森' in lookup('mu', 'mu', 'mu') & lookup('mu', 'lb')
assert ['self-reference', '草', '草', '早'] in rows('review')

search = rows('search')
assert [row[0] for row in search] == sorted(chars)
for char, original, sounds, shapes in search:
    assert {sound + original for sound in sounds.split()} == chars[char]
    assert all(re.fullmatch('[a-z]{2,32}', shape) for shape in shapes.split())
assert sum(not row[3] for row in search) == 4307
assert sum(row[1] in row[3].split() for row in search) == 6697
assert ['傻', 'rw', 'ua', 'rpkxbw rpw'] in search
assert ['跖', 'zu', 'vi', 'zu'] in search
