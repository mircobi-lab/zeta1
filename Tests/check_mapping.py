"""Il file per djay: plist valida, comandi verificati, indirizzi unici, canale giusto."""
import pathlib, plistlib, re, sys
ok = {l.strip() for l in pathlib.Path(sys.argv[2]).read_text(encoding='utf-8').splitlines() if l.strip() and l[0] != '#'}
d = plistlib.load(open(sys.argv[1], 'rb'))
norm = lambda k: re.sub(r'(monitorActive|lineVolume)\d$', r'\1{N}', re.sub(r'turntable\d', 'turntable{N}', k))
rows = [c for c in d['controls'] if 'keyPath' in c]
bad = [c['keyPath'] for c in rows + d['outputs'] if norm(c['keyPath']) not in ok]
addr = [(c['midiMessageType'], c['midiData']) for c in rows]
assert not bad, bad
assert len(rows) == 21 and len(set(addr)) == 21 and len({c['keyPath'] for c in rows}) == 21
assert {a[1] for a in addr if a[0] == 3} == set(range(14, 28)) - {24}
assert {a[1] for a in addr if a[0] == 1} == set(range(37, 45))
assert {c['midiChannel'] for c in rows + d['outputs']} == {2}
assert d['endpointName'] == 'MBStudio91 Z1' and [c['midiData'] for c in d['outputs']] == [60, 61]
print('mappatura djay ok:', len(rows), 'comandi')
