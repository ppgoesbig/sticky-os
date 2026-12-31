#!/usr/bin/env python3
"""Writes the release notes the board shows (About > What's new) as a header.

  python3 firmware/tools/relnotes.py <out.h>     (upload.sh runs it before each build)

They are the messages of the annotated version tags (vX.Y.Z) that this commit
has in its history, newest first: the same text as the GitHub releases, and a
release build has its own, since its tag is made first. Without tags (a shallow
or downloaded copy) no file is written, and About has no What's new.
"""
import os, re, subprocess, sys

RELEASES = 8

def parse(tag, date, message):
    """A tag's lines: "=v1.2.0, Dec 28, 2026", "!Headline", "-A change"..."""
    lines = [l.strip() for l in re.split(r'-----BEGIN (?:PGP|SSH) SIGNATURE-----', message)[0].splitlines()]
    lines = [l for l in lines if l and not l.lstrip('- ').startswith('Independent, open-source firmware')]
    out = [f'={tag}, {date}']
    for l in lines:
        l = re.sub(r'^(?:[-*]\s+)+', '', l).replace('**', '').replace('`', '')
        name = re.match(r'(?:Sticky OS v?\d[\d.]*:?\s*)+', l)  # "Sticky OS 1.20: a better keyboard": the headline
        if name and not any(o[0] == '!' for o in out):
            l = l[name.end():]
            if l:
                out.append('!' + l[0].upper() + l[1:])
        elif l:
            out.append('-' + l)
    return out

def git(*args):
    return subprocess.run(['git', *args], check=True, capture_output=True, text=True, encoding='utf-8').stdout

def releases():
    tags = [t for t in git('tag', '--merged', 'HEAD', '-l', 'v*', '--sort=-v:refname').split() if re.fullmatch(r'v\d+\.\d+\.\d+', t)]
    out = []
    for t in tags:
        kind, date, message = git('for-each-ref', f'refs/tags/{t}',
                                  '--format=%(objecttype)%00%(taggerdate:format:%b %e, %Y)%00%(contents)').split('\0', 2)
        if kind == 'tag':  # a plain tag has no notes, only its commit's message
            out.append(parse(t, ' '.join(date.split()), message))
        if len(out) == RELEASES:
            break
    return out

def header(notes):
    def c(s):
        return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('?', '\\?') + '\\n"'
    return ('// Written by firmware/tools/relnotes.py at each build: not to be edited, or committed.\n'
            '#pragma once\nstatic const char RELNOTES[] =\n' + '\n'.join('    ' + c(l) for r in notes for l in r) + ';\n')

def main():
    path = sys.argv[1]
    try:
        notes = releases()
    except (OSError, subprocess.CalledProcessError) as e:
        print(f'relnotes: no git history here ({e})', file=sys.stderr)
        notes = []
    if not notes:
        if os.path.exists(path):
            os.remove(path)
        print("relnotes: no release tags here: About won't have What's new")
        return
    with open(path, 'w', encoding='utf-8') as f:
        f.write(header(notes))
    print(f'relnotes: {len(notes)} releases, {notes[0][0][1:]} the newest')

if __name__ == '__main__':
    main()
