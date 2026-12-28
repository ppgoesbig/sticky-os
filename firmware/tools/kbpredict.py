#!/usr/bin/env python3
"""Fork: makes sticky-os/kbletters.h, how likely each letter is after two others.

  ./kbpredict.py text.txt [more.txt ...] > ../sticky-os/kbletters.h

The table holds pixels, not probabilities: how far the keyboard (kbpredict.h)
moves a key's edge out (or in) after those two letters. Only the counts of
letters go in; the one there now came from books out of copyright (Project
Gutenberg: Austen's Emma, Persuasion and Sense and Sensibility, Alice in
Wonderland, three of Chesterton's, Bryant's stories, Burgess, Edgeworth, Moby
Dick), as packed by NLTK (nltk_data, corpora/gutenberg.zip).
"""
import math, re, sys

PX_PER_NAT, MOST = 2.2, 10  # firmware/test/kbpredict checks the result
SMOOTH = 20                 # how many letters' worth the shorter context counts for
N = 27                      # a..z, then a space (and anything else that isn't a letter)

count = [[[0] * N for _ in range(N)] for _ in range(N)]
for path in sys.argv[1:]:
    text = open(path, encoding="utf-8", errors="replace").read().lower()
    text = re.sub(r"['’]", "", text)  # don't: typed as one word
    text = " " + re.sub(r"[^a-z]+", " ", text) + " "
    codes = [26, 26] + [26 if c == " " else ord(c) - 97 for c in text]
    for a, b, c in zip(codes, codes[1:], codes[2:]):
        count[a][b][c] += 1

one = [sum(count[a][b][c] for a in range(N) for b in range(N)) + 1 for c in range(N)]
two = [[sum(count[a][b][c] for a in range(N)) for c in range(N)] for b in range(N)]
total = sum(one)

print("// Made by firmware/tools/kbpredict.py from books out of copyright; don't edit.")
print("// [the letter before last][the last letter][this one]: how many pixels this key's edge moves out.")
print("// Letters are 0..25, 26 is a space or anything else.")
print("#pragma once\n#include <stdint.h>\n")
print("static const int8_t KB_LETTERS[27][27][27] = {")
for a in range(N):
    print("    {")
    for b in range(N):
        sb, sab, row = sum(two[b]), sum(count[a][b]), []
        for c in range(N):
            p2 = (two[b][c] + SMOOTH * one[c] / total) / (sb + SMOOTH)
            p = (count[a][b][c] + SMOOTH * p2) / (sab + SMOOTH)
            row.append(max(-MOST, min(MOST, round(PX_PER_NAT * math.log(p * N)))))
        print("        {" + ", ".join(map(str, row)) + "},")
    print("    },")
print("};")
