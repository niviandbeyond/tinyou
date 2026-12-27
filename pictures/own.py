"""Where things come from: the folder mine/ if they are there, else the neutral sample here. mine/ never goes to GitHub.
SAMPLE=1 leaves mine/ out."""
import json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); MINE = os.path.join(HERE, '..', 'mine')
def own(name, sample=None):
    p = os.path.join(MINE, name)
    return p if os.path.exists(p) and not os.environ.get('SAMPLE') else os.path.join(HERE, sample or name)
def addons():
    """Which add-ons to build in: addons/addons.json, or your own mine/addons.json. ADDONS=FILE takes another one, for the tests."""
    if 'spotify' in json.load(open(own('talk.json'), encoding='utf-8')): sys.exit('Please move "spotify" from talk.json to mine/addons.json; see addons/README.md')
    a = json.load(open(os.environ.get('ADDONS') or own('addons.json', '../addons/addons.json'), encoding='utf-8')); s = a.get('spotify') or {}
    return dict(spotify=s.get('client_id', ''), cover=bool(s.get('client_id') and s.get('cover')), discord=bool(a.get('discord')))
def pictures():
    """The emoji that the board has a picture for: read from assets.c, so make that first."""
    s = open(os.path.join(HERE, '../board/Tinyou/assets.c'), encoding='utf-8').read()
    return ''.join(sorted({chr(int(c, 16)) for c in re.findall(r'"icon-([0-9a-f]{4,5})"', s)}))
def talking(T):
    """What the pages need to know: say = from the desk [icon, words, answers], act = from the phone [icon, label, 1 for a hard moment], after = what fits as an answer to it."""
    say = {k: [v['icon'], v['say'].replace('\n', ' '), v['answers']] for k, v in T['replies'].items()}; say['text'] = ['💬', 'Message', ['love', 'hug', 'kiss']]
    return dict(say=say, act={k: [v['icon'], v['label']] + [1] * bool(v.get('low')) for k, v in T['answers'].items()}, after=T['after'])
