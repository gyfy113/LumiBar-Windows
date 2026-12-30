"""Prepare the official battery API for a local Windows build. No network access."""
import hashlib, pathlib, subprocess,sys
sdk=pathlib.Path(sys.argv[1]).resolve()
if hashlib.sha256(sdk.read_bytes()).hexdigest()!='e6da76ecd51ba6ce704ab5a919a82402b75177bd0ae0a6d06345d87ef4797dd4':
    sys.exit('Unexpected Chike SDK version')
entry="""
import {readCmd,parseDataTypeLocal,hexToBytes,parseBattery} from './keylinker-local-codec.js';
export function query(){return readCmd('heartbeat')}
export function battery(s){return String(parseDataTypeLocal(hexToBytes(s))===2 ? parseBattery(s)||0 : 0)}
"""
if sdk.name!='keylinker-local-codec.js': sys.exit('Use the original module name')
js=subprocess.check_output([sys.argv[2],'--bundle','--format=iife','--global-name=Chike','--target=es2015','--charset=ascii','--minify'],input=entry.encode(),cwd=sdk.parent).decode('ascii')
if ')CHIKE"' in js:sys.exit('Unexpected delimiter')
target=pathlib.Path('third_party/chike.h')
target.parent.mkdir(exist_ok=True)
target.write_text('static constexpr wchar_t sdk[]=LR"CHIKE('+js+')CHIKE";\n','ascii')
