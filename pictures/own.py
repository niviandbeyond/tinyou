"""Where things come from: the folder mine/ if they are there, else the neutral sample here. mine/ never goes to GitHub.
SAMPLE=1 leaves mine/ out."""
import os, re
HERE = os.path.dirname(os.path.abspath(__file__)); MINE = os.path.join(HERE, '..', 'mine')
def own(name, sample=None):
    p = os.path.join(MINE, name)
    return p if os.path.exists(p) and not os.environ.get('SAMPLE') else os.path.join(HERE, sample or name)
def pictures():
    """The emoji that the board has a picture for: read from assets.c, so make that first."""
    s = open(os.path.join(HERE, '../board/Tinyou/assets.c'), encoding='utf-8').read()
    return ''.join(sorted({chr(int(c, 16)) for c in re.findall(r'"icon-([0-9a-f]{4,5})"', s)}))
def talking(T):
    """What the pages need to know: say = from the desk [icon, words, answers], act = from the phone [icon, label]."""
    say = {k: [v['icon'], v['say'].replace('\n', ' '), v['answers']] for k, v in T['replies'].items()}; say['text'] = ['💬', 'Message', ['love', 'hug', 'kiss']]
    return dict(say=say, act={k: [v['icon'], v['label']] for k, v in T['answers'].items()})
