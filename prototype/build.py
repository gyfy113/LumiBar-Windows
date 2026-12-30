from pathlib import Path
import sys,json
root=Path(__file__).resolve().parent
marks={k:(root.parent/'brand'/(k+'.svg')).read_text('utf8') for k in 'ABCD'}
html=(root/'index.html').read_text('utf8').replace('__MARKS__',json.dumps(marks)).replace('__SCRIPT__',(root/'app.js').read_text('utf8'))
for path in sys.argv[1:] or ['LumiBar-preview.html']:
    Path(path).write_text(html,'utf8')
