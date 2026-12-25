"""Build local search tables from the pinned source files."""
import argparse
from collections import Counter, defaultdict
from hashlib import sha256
from pathlib import Path
import re
import unicodedata

from shapes import build_search


HASHES = {
    'roots.rs': 'a225c7d6bf881df18d58f85dafed280b31746f68812dd10ba503323d59ab5604',
    'my_ids.txt': '9190bc1fe722153dac9b8326639da8bc11c8c9bb9cc243b3157ea1899218aa7a',
    'ids_lv2.txt': '67e940ff9f0463a5b8d45bb6391f95ee94280d09f96bd882c3d7ff39644cd3c1',
    'output.txt': 'bde3928b0193c9fc462f974e81c10181feaf533fe7fd038a81cb4a60ec6e0cb7',
    'chaizi-jt.txt': 'c341a99fc6a4a4f3169279c451ca55057a22603a5d7a520094378f65e817ad26',
    'pinyin.txt': '5242bb4fb1efe352a9eeda8276c00cb6a503560f2c4a579382e9e2691e9846dc',
}
OUT = Path(__file__).resolve().parent / 'build'


def read_source(directory, name):
    raw = (directory / name).read_bytes()
    if sha256(raw).hexdigest() != HASHES[name]:
        raise ValueError(f'Unexpected source snapshot: {name}')
    return raw.decode('utf-8-sig').splitlines()


# 部件只存完整双拼音节, 不截取个人码表或扩展表的前缀.
FINALS = {
    'ai': 'd', 'an': 'j', 'ang': 'h', 'ao': 'c', 'ei': 'w', 'en': 'f', 'eng': 'g',
    'ia': 'x', 'ian': 'm', 'iang': 'l', 'iao': 'n', 'ie': 'p', 'in': 'b',
    'ing': 'k', 'iong': 's', 'iu': 'q', 'ong': 's', 'ou': 'z', 'ua': 'x',
    'uai': 'k', 'uan': 'r', 'uang': 'l', 'ue': 't', 'ui': 'v', 'un': 'y',
    'uo': 'o', 've': 't',
}


def double_pinyin(reading):
    syllable = ''.join(c for c in unicodedata.normalize('NFD', reading)
                       if c not in '\u0304\u0301\u030c\u0300').replace('u\u0308', 'v')
    if syllable[0] in 'aeo':
        return syllable if len(syllable) == 2 else syllable[0] + FINALS.get(syllable, syllable)
    initial, final = syllable[0], syllable[1:]
    if syllable[:2] in ('zh', 'ch', 'sh'):
        initial = {'zh': 'v', 'ch': 'i', 'sh': 'u'}[syllable[:2]]
        final = syllable[2:]
    return initial + FINALS.get(final, final)


def clean(codes, structures, readings):
    chars = set()
    review = set()
    for row in codes:
        char, code = row.split('\t')
        if len(char) == 1 and re.fullmatch('[a-z]{4}', code):
            chars.add((char, code))
        else:
            review.add(('invalid-code', char, code))

    pinyin = {}
    for line in readings:
        if line.startswith('#'):
            continue
        point, sounds, _, char = line.split()
        if chr(int(point[2:-1], 16)) != char:
            raise ValueError(line)
        if unicodedata.category(char) != 'Co':
            pinyin[char] = tuple(dict.fromkeys(sounds.split(',')))

    splits = set()
    for row in structures:
        target, *variants = row.split('\t')
        target = target.strip()
        for variant in variants:
            parts = variant.split()
            if len(target) != 1 or len(parts) < 2 or '□' in target + variant:
                continue
            if target in parts:
                review.add(('self-reference', target, *parts))
            elif any(len(c) != 1 or unicodedata.category(c) == 'Co' for c in parts):
                review.add(('unknown-part', target, *parts))
            else:
                splits.add((target, *parts))

    counts = Counter(c for _, *parts in splits for c in parts)
    keys = defaultdict(set)
    for part in counts:
        for reading in pinyin.get(part, ()):
            code = double_pinyin(reading)
            if not re.fullmatch('[a-z]{2}', code):
                raise ValueError((part, reading, code))
            keys[part].add(code)
        if part not in keys:
            review.add(('missing-reading', part, str(counts[part])))

    blocked = {row for row in splits if any(c not in keys for c in row[1:])}
    review.update(('unencoded-parts', *row) for row in blocked)
    return {
        'characters': chars,
        'components': {(c, k) for c in keys for k in keys[c]},
        'structures': splits - blocked,
        'readings': {(c, ','.join(sounds)) for c, sounds in pinyin.items()},
        'review': review,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    args = parser.parse_args()
    tables = clean(read_source(args.source, 'output.txt'),
                   read_source(args.source, 'chaizi-jt.txt'),
                   read_source(args.source, 'pinyin.txt'))
    tables['search'] = build_search(tables['characters'], read_source(args.source, 'roots.rs'),
                                    read_source(args.source, 'ids_lv2.txt') + read_source(args.source, 'my_ids.txt'))
    OUT.mkdir(exist_ok=True)
    for name, rows in tables.items():
        with (OUT / (name + '.tsv')).open('w', encoding='utf-8', newline='\n') as output:
            for row in sorted(rows):
                print(*row, sep='\t', file=output)
        print(f'{name}: {len(rows)} rows')
    parts = {c for c, _ in tables['components']}
    targets = {row[0] for row in tables['structures']}
    print(f'{len(parts)} components, {len(targets)} reachable characters')


if __name__ == '__main__':
    main()
