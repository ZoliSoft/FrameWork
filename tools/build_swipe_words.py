#!/usr/bin/env python3
"""Builds modules/customization/swipe_words.txt, the words Swipe Typing can recognise, and how common
each is. Sources (notices in docs/THIRD_PARTY_NOTICES.md): SCOWL 2020.12.07 for which words count
and 12dicts 6.0.2's 2+2+3frq/2+2+3lem for how common they are, both from http://wordlist.aspell.net.

    python3 tools/build_swipe_words.py /path/to/scowl-2020.12.07 /path/to/12dicts-6.0.2

The file is frequency bands, most common first, one word per line and a blank line between bands
(an empty band is an empty line): the keyboard prefers a word from an earlier band. 12dicts gives a
headword's band (1-21); a form listed with it is one band rarer, and a regular inflection (2+2+3lem, for
words SCOWL has) two. A word
12dicts doesn't rank gets a band from its SCOWL size, and no word ranks above its SCOWL size allows
(so archaic forms such as "hath" stay rare). Possessives ('s) and SCOWL's profane and offensive words
are left out; such words are still typed key by key.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'modules' / 'customization' / 'swipe_words.txt'
SIZES = ('10', '20', '35', '40', '50', '55', '60')
# SCOWL size -> (band for a word 12dicts doesn't rank, the most common band it may have)
SIZE_BANDS = {'10': (12, 1), '20': (14, 6), '35': (17, 10), '40': (18, 12), '50': (20, 14), '55': (21, 16), '60': (22, 17)}
KINDS = ('english-words', 'american-words', 'english-contractions', 'english-upper', 'american-upper',
         'english-proper-names', 'american-proper-names')
# 12dicts' frequencies leave contractions out, though they are among the words typed most: by SCOWL size.
CONTRACTION_BANDS = {'10': 5, '35': 7, '40': 9}
# 's that is "is" or "us", not a possessive.
S_CONTRACTIONS = {"it's", "that's", "let's", "there's", "what's", "here's", "he's", "she's", "who's", "where's"}
WORD = re.compile(r"[A-Za-z]+(?:'[A-Za-z]+)?")


def lines(path):
    return path.read_text('latin-1').replace('\r', '').split('\n')


def entries(path):
    """12dicts' lemma lists: (headword, [forms]) with its band (None in 2+2+3lem), markers removed."""
    band, head = None, None
    for line in lines(path):
        found = re.fullmatch(r'-+ (\d+) -+', line.strip())
        if found:
            band = int(found.group(1))
            continue
        text = re.sub(r'->.*', '', line).strip()
        if not text:
            continue
        words = [re.sub(r"[()*!+]", '', part).strip() for part in text.split(',')]
        if line.startswith((' ', '\t')):
            if head:
                yield band, head, words
        else:
            head = words[0]
            yield band, head, []


def bands_from_12dicts(folder):
    lemmatized = folder / 'Lemmatized'
    bands = {}

    def rank(word, band):
        if WORD.fullmatch(word):
            bands[word] = min(bands.get(word, 99), band)

    heads, inflections = {}, {}
    for band, head, forms in entries(lemmatized / '2+2+3frq.txt'):
        heads.setdefault(head, band)
        rank(head, band)
        for form in forms:
            rank(form, band + 1)
    # Regular inflections rank only words SCOWL has (2+2+3lem also lists British and archaic forms).
    for _, head, forms in entries(lemmatized / '2+2+3lem.txt'):
        if head in heads:
            for form in forms:
                if WORD.fullmatch(form):
                    inflections[form] = min(inflections.get(form, 99), heads[head] + 2)
    return bands, inflections


def build(scowl, dicts):
    final = scowl / 'final'
    banned = {word.lower() for name in ('offensive.1', 'profane.1', 'profane.3')
              for word in lines(scowl / 'misc' / name) if word}
    ranked, inflections = bands_from_12dicts(dicts)
    sizes = {}   # word -> its smallest SCOWL size
    for size in SIZES:
        for kind in KINDS:
            path = final / f'{kind}.{size}'
            for word in lines(path) if path.exists() else []:
                sizes.setdefault(word, size)
    words = {}
    for word in set(sizes) | set(ranked):
        letters = word.replace("'", '')
        if not WORD.fullmatch(word) or len(letters) < 2 or word.lower() in banned:
            continue
        if word.endswith("'s") and word.lower() not in S_CONTRACTIONS:
            continue
        size = sizes.get(word)
        default, floor = SIZE_BANDS[size] if size else (22, 1)
        words[word] = max(ranked.get(word, inflections.get(word, default) if size else default), floor)
        if "'" in word:
            words[word] = CONTRACTION_BANDS.get(size, words[word]) if word.lower() not in S_CONTRACTIONS else 5
    # A capitalised word that is also an ordinary one (Bill, bill): the ordinary one is enough.
    words = {word: band for word, band in words.items()
             if word.islower() or word.lower() not in words or word.startswith("I'")}
    blocks = [[] for _ in range(max(words.values()))]
    for word, band in words.items():
        blocks[band - 1].append(word)
    return '\n\n'.join('\n'.join(sorted(block)) for block in blocks) + '\n'


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    OUT.write_text(build(Path(sys.argv[1]), Path(sys.argv[2])), 'utf-8')
    blocks = OUT.read_text('utf-8').rstrip('\n').split('\n\n')
    print(OUT, sum(len(block.split()) for block in blocks), 'words in', len(blocks), 'bands')
