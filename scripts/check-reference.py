#!/usr/bin/env python3
"""Check reference integrity and optionally compile every tutorial fragment."""
from pathlib import Path
from html.parser import HTMLParser
import argparse, hashlib, json, os, re, subprocess, sys
ROOT=Path(__file__).resolve().parent.parent
class Page(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True);self.ids=[];self.links=[];self.sources=[];self.symbols=[];self.tags=[];self.embedded={};self.current=None;self.chunks=[];self.wit_codes={};self.current_wit=None;self.wit_chunks=[];self.latest_symbol=None
    def handle_starttag(self,tag,attrs):
        a=dict(attrs)
        if 'id' in a:self.ids.append(a['id'])
        if a.get('href','').startswith('#'):self.links.append(a['href'][1:])
        if 'data-src' in a:
            self.sources.append(a['data-src']);self.current=a['data-src'];self.chunks=[]
        if 'data-api-symbol' in a:
            self.symbols.append(a['id']);self.latest_symbol=a['id']
        if tag=='code' and 'language-wit' in a.get('class','').split():
            self.current_wit=self.latest_symbol;self.wit_chunks=[]
        if tag in ('details','section','table'):self.tags.append(tag)
    def handle_data(self,data):
        if self.current is not None:self.chunks.append(data)
        if self.current_wit is not None:self.wit_chunks.append(data)
    def handle_endtag(self,tag):
        if tag=="code" and self.current_wit is not None:
            self.wit_codes[self.current_wit]="".join(self.wit_chunks);self.current_wit=None
        if tag=="code" and self.current is not None:
            self.embedded[self.current]="".join(self.chunks);self.current=None
        if tag in ('details','section','table'):
            assert self.tags and self.tags.pop()==tag, 'Malformed '+tag+' nesting'
def main():
    parser=argparse.ArgumentParser();parser.add_argument('--compile-snippets',action='store_true');args=parser.parse_args()
    data=json.loads((ROOT/'reference/inventory.json').read_text());version=json.loads((ROOT/'reference/version.json').read_text())
    for path,digest in version['sha256'].items():assert hashlib.sha256((ROOT/'reference/snapshot'/path).read_bytes()).hexdigest()==digest,path
    assert not data['unmatched']
    symbols=data['symbols'];ids={s['id'] for s in symbols};assert len(ids)==len(symbols)
    modules={m['name'] for m in data['modules']}
    guides=json.loads((ROOT/'reference/guides.json').read_text());notes=json.loads((ROOT/'reference/notes.json').read_text())
    assert set(guides)==modules;assert set(notes)<=ids
    for name,g in guides.items():assert g['intro'] and g['steps'] and g['pitfalls'],name
    for sym in symbols:
        assert sym['c'] and sym['cpp'],sym['id']
        # The pinned source line points at the declaration/attribute block.
        lines=(ROOT/'reference/snapshot/wit'/sym['source']).read_text().splitlines()
        nearby='\n'.join(lines[sym['line']-1:sym['line']+8])
        assert sym['name'] in nearby or sym['name']=='constructor',(sym['id'],sym['line'])
    page=Page();source=(ROOT/'index.html').read_text();page.feed(source);assert not page.tags
    assert len(page.ids)==len(set(page.ids)),'Duplicate HTML ids'
    assert set(page.links)<=set(page.ids),'Broken anchors: '+repr(set(page.links)-set(page.ids))
    assert set(page.symbols)==ids,'Page/inventory symbol mismatch'
    assert set(page.wit_codes)==ids,'Missing language-neutral contracts'
    for sym in symbols:
        expected_wit='\n'.join(line.rstrip() for line in sym['wit'].split('\n'))
        assert page.wit_codes[sym['id']]==expected_wit,'Changed WIT contract text: '+sym['id']
    expected={str(p.relative_to(ROOT)) for base in ('examples','reference/snippets') for p in (ROOT/base).rglob('*') if p.suffix in ('.c','.cpp') and 'build' not in p.parts}
    assert set(page.sources)==expected,'Missing or unexpected embedded sources'
    for path in expected:assert page.embedded[path]==(ROOT/path).read_text().rstrip(), 'Stale embedded source: '+path
    assert '<!-- API_REFERENCE -->' not in source and '<code data-src=' in source
    assert 'function revealApiTarget()' in source and '[data-api-symbol]' in source
    print(f'Checked {len(ids)} declarations, {len(modules)} module guides, {len(page.links)} anchors and {len(expected)} source embeds.')
    if args.compile_snippets:
        sdk=Path(os.environ.get('WASI_SDK_PATH',str(Path.home()/'opt/wasi-sdk-34.0-x86_64-linux')))
        api=Path(os.environ.get('PUMPKIN_API_DIR',str(Path.home()/'opt/pumpkin-api')))
        count=0
        for p in sorted((ROOT/'reference/snippets').glob('*')):
            if p.suffix not in ('.c','.cpp'):continue
            cpp=p.suffix=='.cpp';cmd=[str(sdk/'bin'/('wasm32-wasip3-clang++' if cpp else 'wasm32-wasip3-clang')),'-fsyntax-only','-I'+str(api/'include'),str(p)]
            if cpp:cmd+=['-std=c++23','-fno-exceptions','-fbracket-depth=1024']
            subprocess.run(cmd,check=True);count+=1
        print(f'{count} tutorial fragments passed compiler checks (not standalone plugins).')
if __name__=='__main__':main()
