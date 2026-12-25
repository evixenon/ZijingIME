"""Expand pinned IDS expressions into independent shape search records."""
from collections import defaultdict
from pathlib import Path
import re


OPERATORS = '⿰⿱⿲⿳⿴⿵⿶⿷⿸⿹⿺⿻'


def build_search(chars, roots, structures):
    common, first, last = [dict(re.findall(r"\('(.)', '([a-z])'\)", block.split('];')[0]))
                           for block in '\n'.join(roots).split(' = [')[1:4]]
    ids = {}
    for line in structures:
        if '\t' not in line:
            continue
        char, seq, *_ = line.split('\t')
        seq = re.split('[;(]|//', seq)[0]
        if seq and seq[0] in OPERATORS:
            ids[char] = seq

    def expand(char, parents=(), position=None):
        if parents:
            key = position.get(char, common.get(char))
            if key:
                return key
        if char in parents or char not in ids or len(parents) > 12:
            raise ValueError
        tokens = iter(ids[char])

        def walk(place):
            c = next(tokens, None)
            if not c:
                raise ValueError
            if c in OPERATORS:
                left = walk(first)
                middle = walk({}) if c in '⿲⿳' else ''
                return left + middle + walk(last)
            return expand(c, parents + (char,), place)

        shape = walk({})
        if next(tokens, None):
            raise ValueError
        return shape

    sounds = defaultdict(set)
    original = {}
    for char, code in chars:
        sounds[char].add(code[:2])
        if original.setdefault(char, code[2:]) != code[2:]:
            raise ValueError(f'Conflicting shapes: {char}')

    shapes = defaultdict(set)
    for char, key in original.items():
        try:
            shape = expand(char)
        except ValueError:
            continue
        if shape[0] + shape[-1] == key:
            shapes[char].add(shape)

    manual = Path(__file__).with_name('manual.tsv')
    for line in manual.read_text(encoding='utf-8-sig').splitlines():
        char, key = line.split('\t')
        if char not in original or not re.fullmatch('[a-z]{2,32}', key):
            raise ValueError(f'Invalid manual shape: {line}')
        shapes[char].add(key)
    return [(c, key, ' '.join(sorted(sounds[c])), ' '.join(sorted(shapes[c])))
            for c, key in original.items()]
