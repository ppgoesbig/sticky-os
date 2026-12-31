import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
from relnotes import header, parse

END = '\n\nIndependent, open-source firmware for the Seeed reTerminal Sticky. Not made by or affiliated with Seeed Studio.\n'

def same(what, got, want):
    if got != want:
        sys.exit(f'{what}:\n  got  {got}\n  want {want}')

same('a release', parse('v1.20.0', 'Dec 28, 2026', 'Sticky OS 1.20: a better keyboard\n\n- Timer: `0:00`\n- **Voice**: a banner' + END),
     ['=v1.20.0, Dec 28, 2026', '!A better keyboard', '-Timer: 0:00', '-Voice: a banner'])
same('v1.16.0, with its name twice and dashes twice',
     parse('v1.16.0', 'Dec 6, 2026', 'Sticky OS 1.16: Sticky OS 1.16.0\n\n- Sticky OS 1.16: battery life.\n- - Battery: 80 MHz' + '\n- Independent, open-source firmware for the Seeed.' + END),
     ['=v1.16.0, Dec 6, 2026', '!Battery life.', '-Battery: 80 MHz'])
same('a signature is left out', parse('v1.2.0', 'Jan 1, 2027', 'Sticky OS 1.2: x y\n-----BEGIN PGP SIGNATURE-----\nabc\n'), ['=v1.2.0, Jan 1, 2027', '!X y'])
same('quotes and backslashes', header([['-say "hi" \\ why??']]).splitlines()[-1], '    "-say \\"hi\\" \\\\ why\\?\\?\\n";')
print('relnotes: ok')
