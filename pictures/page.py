"""Puts a picture and the festivals into page.html, and writes page.h, festivals.h, talk.h and addons.h.   python3 page.py FRAME.rgb page.h"""
import base64, gzip, io, json, os, sys
from PIL import Image
from own import addons, own, pictures, talking
im = Image.frombytes('RGB', (320, 240), open(sys.argv[1], 'rb').read()); b = io.BytesIO()
im.resize((640, 480), Image.LANCZOS).save(b, 'JPEG', quality=80)
F = json.load(open(own('festivals.json'), encoding='utf-8'))['festivals']
DAYS, MONTHS = 'sun mon tue wed thu fri sat'.split(), 'jan feb mar apr may jun jul aug sep oct nov dec'.split()
def festival(f):                                         # one line of festivals.h, see Festival in Plan.h and the note in festivals.json
    r = f.get('rule', '').split(); shift = int(r.pop()) if r and r[-1][0] in '+-' else 0; month = day = nth = 0; first = 0; years = []
    if r and r[0] == 'easter': when = 'Easter'
    elif r: when = 'Weekday'; month, day, nth = MONTHS.index(r[0]) + 1, DAYS.index(r[1]), 5 if r[2] == 'last' else int(r[2])
    elif 'day' in f: when = 'Date'; month, day = int(f['day'][:2]), int(f['day'][2:])
    else: when = 'List'; first = min(map(int, f['years'])); years = [int(f['years'][str(first + i)]) for i in range(len(f['years']))]
    return '  { "%s", %s, "%s", "%s", Festival::%s, %d, %d, %d, %d, %s, %d, %d, %d, %s },\n' % (f['id'], '"%s-eve"' % f['id'] if 'wish' in f else 'nullptr', f['icon'], f['name'], when, month, day, nth, shift,
        'true' if f.get('off') else 'false', {None: 0, 'monday': 1, '+2': 2}[f.get('extra')], first, len(years), '(const uint16_t[]){ %s }' % ', '.join(map(str, years)) if years else 'nullptr')
T = json.load(open(own('talk.json'), encoding='utf-8'))
him = io.BytesIO(); face = own('him.png', 'sample/him.png')
if os.path.exists(face): Image.open(face).convert('RGBA').save(him, 'WEBP', quality=82, method=6)
talk = dict(her=T['her'], him=T['him'], **talking(T))
note = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../cloud/page/note.js'), encoding='utf-8').read()
page = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'page.html'), encoding='utf-8').read().replace('@PICTURE@', base64.b64encode(b.getvalue()).decode()).replace('@HIM@', base64.b64encode(him.getvalue()).decode()).replace('@NOTE@', 'const PICTURES=' + json.dumps(pictures(), ensure_ascii=False) + ';\n' + note).replace('@TALK@', json.dumps(talk, ensure_ascii=False, separators=(',', ':')))
small = gzip.compress(page.encode(), 9, mtime=0)            # the phone unpacks it; that is quicker to send and leaves more room on the board
open(sys.argv[2], 'w', encoding='utf-8').write('#pragma once\n// Made from pictures/page.html by pictures/page.py, packed with gzip. Do not edit.\nstatic const uint8_t PAGE[] PROGMEM = {\n' + ''.join(','.join(map(str, small[i:i + 32])) + ',\n' for i in range(0, len(small), 32)) + '};\n')
open(os.path.join(os.path.dirname(sys.argv[2]), 'festivals.h'), 'w', encoding='utf-8').write('#pragma once\n// Made from pictures/festivals.json by pictures/page.py. Do not edit.\n#include "src/tinypeople/Plan.h"\nstatic const Festival FESTIVALS[] = {\n'
    + ''.join(map(festival, F)) + '};\n')
A = addons()
open(os.path.join(os.path.dirname(sys.argv[2]), 'addons.h'), 'w', encoding='utf-8').write('#pragma once\n// Made from addons.json by pictures/page.py. Do not edit.\n'
    + ''.join('static const bool ADDON_%s = %s;\n' % (k.upper(), 'true' if A[k] else 'false') for k in ('spotify', 'cover', 'discord')))
def three(l): return '{ ' + ', '.join('"%s"' % x for x in l) + ' }'
open(os.path.join(os.path.dirname(sys.argv[2]), 'talk.h'), 'w', encoding='utf-8').write('#pragma once\n// Made from pictures/talk.json by pictures/page.py. Do not edit.\n#include "src/tinypeople/Talk.h"\n'
    + 'static const TalkReply TALK_REPLIES[] = {\n' + ''.join('  { "%s", "%s", "%s", "%s" },\n' % (k, v.get('does', 'forme'), v['icon'], v.get('desk', v['say']).replace('\n', ' ')) for k, v in T['replies'].items()) + '};\n'
    + 'static const TalkAfter TALK_AFTER[] = {\n' + ''.join('  { "%s", %s, %s },\n' % (k, 'true' if T['answers'].get(k, {}).get('low') else 'false', three(v)) for k, v in T['after'].items()) + '};\n'
    + 'static const TalkTime TALK_TIMES[] = {\n' + ''.join('  { %d, %s },\n' % (h, three(v)) for h, v in T['times']) + '};\n'
    + 'static const TalkMore TALK_MORE[] = {\n' + ''.join('  { %s },\n' % three(v) for v in T['more']) + '};\n'
    + 'static const TalkLists TALK = { ' + ', '.join('%s, sizeof %s / sizeof %s[0]' % (n, n, n) for n in ('TALK_REPLIES', 'TALK_AFTER', 'TALK_TIMES', 'TALK_MORE')) + ' };\n'
    + '#define TALK_HER "%s"\n#define TALK_HIM "%s"\n' % (T['her'], T['him']) + '#define TALK_ANSWERS %d\n' % len(T['answers']) + '#define TALK_ACTIONS ' + ' '.join('{ "%s", "%s", "%s", "%s", %s },' % (k, v['icon'], v['label'], k, 'true' if v.get('button') else 'false') for k, v in T['answers'].items()) + '\n')
