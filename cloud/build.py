"""Puts the post office, the setup and the page into one file for AWS CloudFormation.   python3 build.py OUT.yaml
Needs: npm install (esbuild and qr, see package.json)."""
import base64, json, os, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); at = lambda *p: os.path.join(HERE, *p); read = lambda *p: open(at(*p), encoding='utf-8').read()
sys.path.insert(0, at('../pictures'))
from own import addons, own, pictures, talking
A = addons()
T = json.load(open(own('talk.json'), encoding='utf-8'))
acts = [m for m in re.findall(r'^  \{ "(\w+)",\s*"([^"]+)",\s*"([^"]+)"', read('../board/Tinyou/config.h'), re.M)] + [(k, v['icon'], v['label']) for k, v in T['answers'].items() if v.get('button')]
words = dict(actions=acts, **talking(T))
for k, v in T['replies'].items(): words['say'][k][1] = v.get('desk', v['say']).replace('\n', ' ')
files = {n: open(at('page', n), 'rb').read() for n in sorted(os.listdir(at('page'))) if n not in ('words.js', 'qr.js', 'config.js')}
files['words.js'] = ('const WORDS=' + json.dumps(words, ensure_ascii=False, separators=(',', ':')) + ';\nconst PICTURES=' + json.dumps(pictures(), ensure_ascii=False) + ';\nconst SPOTIFY=' + json.dumps(A['spotify']) + ';\n').encode()      # the public name of your own Spotify app, or nothing
files['qr.js'] = subprocess.run([at('node_modules/.bin/esbuild'), '--bundle', '--minify', '--format=iife', '--target=safari16', '--legal-comments=inline'], input=b"import {decodeQR} from 'qr/decode.js';self.readQr=i=>decodeQR(i);", cwd=HERE, capture_output=True, check=True).stdout
if os.environ.get('PAGE'):                                # a folder to look at or test the page from
    for n, b in files.items(): open(os.path.join(os.environ['PAGE'], n), 'wb').write(b)
setup = read('setup.js').replace('/*FILES*/{}', json.dumps({n: base64.b64encode(b).decode() for n, b in files.items()}))
jpeg = A['cover'] and subprocess.run([at('node_modules/.bin/esbuild'), '--bundle', '--minify', '--format=iife', '--global-name=jpeg', '--platform=node', '--legal-comments=inline'], input=b"import decode from 'jpeg-js/lib/decoder.js';export default decode;", cwd=HERE, capture_output=True, check=True).stdout.decode()
post = 'const MUSIC = %s;\n' % ('true' if A['spotify'] else 'false') + read('post.js') + (read('cover.js').split("if (typeof module")[0] + jpeg if A['cover'] else '')
if os.environ.get('PAGE'): open(os.path.join(os.environ['PAGE'], '_post.js'), 'w', encoding='utf-8').write(post)      # for the test
out = read('stack.yaml').replace(' @MUSIC@', ' https://accounts.spotify.com' if A['spotify'] else '')      # the page may talk to Spotify only when it has to
for mark, code in (('@POST@', post), ('@SETUP@', setup)): out = re.sub(r'^( *)' + mark + '$', lambda m: '\n'.join(m[1] + l if l else '' for l in code.rstrip('\n').split('\n')), out, flags=re.M)
import hashlib
out = out.replace('@VERSION@', hashlib.sha256(setup.encode()).hexdigest()[:12])
open(sys.argv[1], 'w', encoding='utf-8').write(out); print(len(out), 'bytes of 1,000,000')
assert len(out.encode()) < 1000000
