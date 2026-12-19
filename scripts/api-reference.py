#!/usr/bin/env python3
"""Build the offline API reference from reviewed prose and a pinned source snapshot.

--write-inventory explicitly accepts an API snapshot update.
--check compares extracted symbols and snapshot hashes to the committed inventory.
--html checks first, then emits HTML for scripts/build.mjs. No network is used.
"""
from pathlib import Path
import argparse, hashlib, html, json, re, sys
ROOT = Path(__file__).resolve().parent.parent
SNAP = ROOT / 'reference/snapshot'

def mask(s):
    return re.sub(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"', lambda m: re.sub(r'[^\n]', ' ', m[0]), s)

def close(s, start, left='{', right='}'):
    depth = 1
    for i in range(start + 1, len(s)):
        if s[i] == left: depth += 1
        elif s[i] == right:
            depth -= 1
            if not depth: return i
    raise ValueError('Unclosed delimiter')

def entries(s, offset=0):
    """Split WIT interface/resource members, retaining comments and line offsets."""
    m = mask(s); i = 0
    while i < len(s):
        while i < len(s) and m[i].isspace(): i += 1
        if i >= len(s): break
        start = i; j = i
        while j < len(s):
            if m[j] == '{':
                j = close(m, j) + 1
                if j < len(s) and m[j] == ';': j += 1
                break
            if m[j] == ';': j += 1; break
            j += 1
        prefix = s[:start]  # only the adjacent doc block
        lines = prefix.splitlines(); docs=[]
        for line in reversed(lines):
            stripped=line.strip()
            if stripped.startswith('///'): docs.append(stripped[3:].strip())
            elif not stripped or stripped.startswith('@'): continue
            else: break
        raw=s[start:j].strip()
        # Attributes can precede a declaration and are part of this span.
        clean=re.sub(r'@\w+\([^)]*\)\s*', '', raw)
        yield clean, '\n'.join(reversed(docs)), offset+start, raw
        i=j

def snake(s): return s.replace('%','').replace('-','_')
def pascal(s): return ''.join(x[:1].upper()+x[1:] for x in s.replace('%','').split('-'))
def anchor(module, resource, name): return 'api-'+'-'.join(x for x in (module,resource,name) if x).replace('%','')

def cpp_scopes(source):
    masked=mask(source); stack=[]; ranges=[]
    # Locate namespaces and classes independently; only resource class methods
    # and namespace functions are used for signature matching.
    for m in re.finditer(r'\b(namespace|class|struct|enum\s+class)\s+(\w+)[^;{}]*\{', masked):
        end=close(masked,m.end()-1)
        ranges.append((m.start(),end,m[1],m[2],m.end()))
    return ranges

def extract():
    c=(SNAP/'plugin.h').read_text(); cpp=(SNAP/'plugin_cpp.h').read_text()
    cm=mask(c); pm=mask(cpp); cranges=cpp_scopes(cpp)
    cdefs={}
    for m in re.finditer(r'\btypedef\b',cm):
        end=cm.find(';',m.end());brace=cm.find('{',m.end())
        if brace!=-1 and brace<end: end=cm.find(';',close(cm,brace)+1)
        decl=c[m.start():end+1].strip(); names=re.findall(r'\b(\w+)\s*;',cm[m.start():end+1])
        if names: cdefs[names[-1]]=decl
    macros={}
    for m in re.finditer(r'^#define ([A-Z][A-Z0-9_]+)[^\n]*',c,re.M):macros[m[1]]=m[0]
    cfunc={}
    for m in re.finditer(r'(?m)^[ \t]*(?:extern\s+)?(?:[\w]+[ \t*]+)+?(\w+)\s*\([^;{}]*\)\s*;',cm):
        cfunc[m[1]]=c[m.start():m.end()].strip()
    # Generated namespace declarations never have function bodies. Preserve
    # the original type spelling, constness, overloads and reference qualifiers.
    pfunc={}
    for m in re.finditer(r'^\s*([^\n;{}]*?\b(\w+)\s*\([^;{}]*?\)\s*(?:const\s*)?);',pm,re.M):
        scopes=[r for r in cranges if r[0]<m.start()<r[1]]
        ns=[r[3] for r in scopes if r[2]=='namespace']
        owners=[r[3] for r in scopes if r[2] in ('class','struct')]
        if 'plugin' not in ns: continue
        module=ns[-1]; owner=owners[-1] if owners else ''
        text=re.sub(r'//[^\n]*', '', cpp[m.start():m.end()]).strip()
        if re.search(r'~\s*'+re.escape(m[2])+r'\s*\(',text) or 'wit::ResourceImportBase &&' in text: continue
        pfunc.setdefault((module,owner,m[2]),[]).append(text)
    types={}
    for a,b,kind,name,start in cranges:
        scopes=[r for r in cranges if r[0]<a<r[1]]
        ns=[r[3] for r in scopes if r[2]=='namespace']
        owners=[r for r in scopes if r[2] in ('class','struct','enum class')]
        if 'plugin' in ns and not owners:
            types[(ns[-1],name)]=cpp[a:b+1]+';'
    for m in re.finditer(r'^\s*using\s+(\w+)\s*=\s*[^;]+;', pm, re.M):
        ns=[r[3] for r in cranges if r[0]<m.start()<r[1] and r[2]=='namespace']
        if 'plugin' in ns: types[(ns[-1],m[1])]=cpp[m.start():m.end()].strip()
    modules=[]; symbols=[]; unmatched=[]
    for file in sorted((SNAP/'wit').glob('*.wit')):
        text=file.read_text(); masked=mask(text)
        for mod in re.finditer(r'\b(interface|world)\s+(%?[\w-]+)\s*\{',masked):
            module=mod[2].lstrip('%'); start=mod.end(); end=close(masked,start-1)
            modules.append({'name':module,'file':file.name,'kind':mod[1]})
            def add(raw,doc,pos,full,resource=''):
                without_comments=re.sub(r'//[^\n]*','',raw).strip()
                kindmatch=re.match(r'(resource|record|variant|enum|flags|type)\s+(%?[\w-]+)',without_comments)
                funcmatch=re.match(r'(?:(export)\s+)?(%?[\w-]+)\s*:\s*((?:async\s+)?(?:static\s+)?func)\s*\(',without_comments)
                ctor=re.match(r'constructor\s*\(',without_comments)
                if kindmatch:
                    kind,name=kindmatch.groups();name=name.lstrip('%')
                elif funcmatch: kind='function';name=funcmatch[2].lstrip('%')
                elif ctor: kind='function';name='constructor'
                else:
                    if re.match(r'(use |import |export |package )',without_comments): return
                    raise ValueError(f'Unrecognized WIT member {module}: {without_comments[:100]}')
                line=text.count('\n',0,pos)+1
                data={'id':anchor(module,resource,name),'module':module,'resource':resource,'name':name,'kind':kind,'docs':doc,'wit':raw,'source':file.name,'line':line}
                if kind=='resource':
                    data['wit']=without_comments.split('{')[0].strip()+' { … }'
                    data['cpp']=f'// Resource class: pumpkin::plugin::{snake(module)}::{pascal(name)} (resource class)'
                    data['c']=f'// Owned handle: pumpkin_plugin_{snake(module)}_own_{snake(name)}_t\n// Borrowed handle: pumpkin_plugin_{snake(module)}_borrow_{snake(name)}_t'
                elif kind=='function':
                    mode='static' if re.search(r':\s*static\s+func',without_comments) else 'method'
                    if ctor: cname=f'pumpkin_plugin_{snake(module)}_constructor_{snake(resource)}'
                    elif module=='plugin': cname='exports_plugin_'+snake(name)
                    elif resource: cname=f'pumpkin_plugin_{snake(module)}_{mode}_{snake(resource)}_{snake(name)}'
                    else: cname=f'pumpkin_plugin_{snake(module)}_{snake(name)}'
                    # Exported interfaces use a distinct generated namespace.
                    candidates=[cname,'exports_'+cname]
                    cname=next((x for x in candidates if x in cfunc),cname)
                    data['c_name']=cname;data['c']=cfunc.get(cname,'')
                    # Packed C argument records are necessary to call these
                    # functions; show their exact layout next to the function.
                    packed=cname+'_args_t'
                    if packed in cdefs: data['c']=cdefs[packed]+'\n\n'+data['c']
                    key=(snake(module),pascal(resource) if resource else '',pascal(resource) if ctor else pascal(name))
                    matches=pfunc.get(key,[])
                    if module=='plugin': matches=pfunc.get(('plugin','',pascal(name)),[])
                    # metadata and gametest callbacks are exports-only namespaces.
                    data['cpp']='\n'.join(dict.fromkeys(matches))
                    namespace=['pumpkin','plugin',snake(module)]
                    if module=='plugin': namespace=['exports','plugin']
                    elif module in ('metadata','gametest-callbacks'): namespace=['exports','pumpkin','plugin',snake(module)]
                    data['cpp_name']='::'.join(namespace+([pascal(resource)] if resource else [])+[pascal(resource) if ctor else pascal(name)])
                    data['async']=bool(re.search(r':\s*async\s+func',without_comments))
                    if not data['c'] or not data['cpp']: unmatched.append((data['id'],bool(data['c']),bool(data['cpp']),key,cname))
                else:
                    key=(snake(module),pascal(name));data['cpp']=types.get(key,'')
                    if not data['cpp'] and kind=='type': data['cpp']='// This WIT alias is inlined by the generator; no standalone C++ declaration exists in this namespace.\n// '+without_comments
                    # C typedef definitions can contain braces and nested structs.
                    cname=f'pumpkin_plugin_{snake(module)}_{snake(name)}_t'
                    if module in ('metadata','gametest-callbacks'): cname='exports_'+cname
                    data['c']=cdefs.get(cname,'')
                    if kind in ('enum','flags','variant'):
                        prefix=cname[:-2].upper()+'_'
                        constants=[value for key,value in macros.items() if key.startswith(prefix)]
                        if constants:data['c']+='\n\n'+'\n'.join(constants)
                symbols.append(data)
                if kind=='resource':
                    inner=full[full.index('{')+1:full.rfind('}')]
                    innerpos=pos+full.index('{')+1
                    for args in entries(inner,innerpos): add(*args,resource=name)
            for args in entries(text[start:end],start): add(*args)
    expected_functions=sum(len(re.findall(r'(?:\bfunc|\bconstructor)\s*\(',mask(p.read_text()))) for p in (SNAP/'wit').glob('*.wit'))
    expected_types=sum(len(re.findall(r'\b(?:resource|record|variant|enum|flags|type)\s+%?[\w-]+\s*(?:\{|=)',mask(p.read_text()))) for p in (SNAP/'wit').glob('*.wit'))
    if expected_types!=sum(s['kind']!='function' for s in symbols): raise ValueError('Type inventory does not cover WIT declarations')
    if expected_functions!=sum(s['kind']=='function' for s in symbols): raise ValueError('Function inventory does not cover WIT declarations')
    ids=[s['id'] for s in symbols]
    if len(ids)!=len(set(ids)): raise ValueError('Duplicate symbol IDs')
    return {'modules':modules,'symbols':symbols,'unmatched':unmatched}

E=lambda x:html.escape("\n".join(line.rstrip() for line in str(x).split("\n")),quote=True)

def linktypes(declaration, module, index):
    # WIT is shown separately; link named types to the same module first,
    # then to a unique definition elsewhere. Built-in types remain plain text.
    declaration="\n".join(line.rstrip() for line in declaration.split("\n"))
    def sub(m):
        token=m[0].lstrip('%'); targets=index.get(token,[])
        local=[x for x in targets if x['module']==module]
        target=(local or targets)
        if len(target)==1: return '<a href="#'+target[0]['id']+'">'+E(m[0])+'</a>'
        return E(m[0])
    out=[];cursor=0
    for match in re.finditer(r'%?[a-z][a-z0-9-]*',declaration):
        out.append(html.escape(declaration[cursor:match.start()],quote=True))
        out.append(sub(match));cursor=match.end()
    out.append(html.escape(declaration[cursor:],quote=True))
    return ''.join(out)

def split_types(text):
    parts=[]; start=0; depth=0
    for i,ch in enumerate(text):
        if ch in '<({':depth+=1
        if ch in '>)}':depth-=1
        if ch==',' and depth==0:parts.append(text[start:i].strip());start=i+1
    if text[start:].strip():parts.append(text[start:].strip())
    return parts

def type_help(t):
    t=t.strip()
    if t.startswith('option<'):return 'Optional: handle the absent case before using the value.'
    if t.startswith('result<'):return 'Success or failure: inspect the result discriminant; preserve the error detail.'
    if t.startswith('list<'):return 'A sequence, not one value. C results need the matching list free helper.'
    if t.startswith('borrow<'):return 'Borrowed resource: do not drop or retain it past its documented lifetime.'
    if t=='string':return 'Text: C uses a length-aware string; C++ input views do not own their backing memory.'
    if t=='bool':return 'True/false; read the function description to determine what each outcome means.'
    if t.startswith('tuple<'):return 'Ordered values; preserve the declared order when reading the tuple.'
    if t in ('u8','u16','u32','u64'):return 'Unsigned integer; no negative values. Domain-specific limits are in the upstream contract.'
    if t in ('s8','s16','s32','s64'):return 'Signed integer; domain-specific meaning and limits depend on the function.'
    if t in ('f32','f64'):return 'Floating-point number; use only the units/ranges documented for this operation.'
    if t=='char':return 'One Unicode scalar value, not a byte string.'
    if t=='_':return 'No success payload.'
    return 'Named API type: follow its type link for fields, cases and resource ownership.'

def parameters(sym,index):
    raw=re.sub(r'//[^\n]*','',sym['wit']);m=re.search(r'(?:func|constructor)\s*\(',raw)
    if not m:return ''
    begin=m.end()-1;end=close(raw,begin,'(',')');params=split_types(raw[begin+1:end])
    out=[]
    if params:
        out.append('<div class="table-wrap"><table><thead><tr><th>Parameter</th><th>Type</th><th>How to read it</th></tr></thead><tbody>')
        for param in params:
            name,t=param.split(':',1)
            out.append('<tr><td><code>'+E(name.strip())+'</code></td><td><code>'+linktypes(t.strip(),sym['module'],index)+'</code></td><td>'+E(type_help(t))+'</td></tr>')
        out.append('</tbody></table></div>')
    result=raw[end+1:].strip().rstrip(';').strip()
    if result.startswith('->'):
        t=result[2:].strip();out.append('<p><strong>Return contract:</strong> <code>'+linktypes(t,sym['module'],index)+'</code> — '+E(type_help(t))+'</p>')
    elif sym['name']=='constructor':out.append('<p><strong>Return contract:</strong> a new owned resource handle. Release it when finished, or transfer it to a consuming call.</p>')
    else:out.append('<p><strong>Return contract:</strong> no application payload. For async C calls, the immediate subtask status describes execution, not an application result.</p>')
    return ''.join(out)

def render(data):
    guides=json.loads((ROOT/'reference/guides.json').read_text())
    notes=json.loads((ROOT/'reference/notes.json').read_text())
    assert set(guides)=={m['name'] for m in data['modules']}, 'Every module needs a reviewed guide'
    assert set(notes)<={s['id'] for s in data['symbols']}, 'Call note targets a missing symbol'
    version=json.loads((ROOT/'reference/version.json').read_text())
    index={}
    for sym in data['symbols']:
        if sym['kind']!='function': index.setdefault(sym['name'],[]).append(sym)
    out=['<section class="doc-section" id="api-reference-section"><p class="eyebrow">Complete public API</p><h2 id="api-reference">Find a task, then find the call</h2>',
         '<p class="lead">A beginner’s field guide and searchable reference to every declaration in the pinned Pumpkin WIT API, with C and C++ signatures from the matching release headers. Expand a symbol for its contract and use the tutorials for complete plugin structure.</p>',
         '<p>Snapshot: <strong>'+E(version['package'])+'</strong>; API commit <code>'+version['api_commit'][:12]+'</code>, WIT commit <code>'+version['wit_commit'][:12]+'</code>, wit-bindgen '+version['wit_bindgen']+'. Host configuration notes elsewhere in this guide use the older, separately identified server snapshot; they are not a compatibility guarantee for this API.</p>',
         '<p><strong>'+str(len(data['symbols']))+' declarations across '+str(len(data['modules']))+' interfaces/worlds.</strong> Each function has its actual header signatures; type entries retain their field/member documentation. Search by task, WIT name, C symbol or C++ method. Copied snippets are building blocks unless explicitly labeled complete plugins.</p>',
         '<nav class="api-directory" aria-label="API modules">']
    for mod in data['modules']:
        out.append('<a href="#api-module-'+mod['name']+'">'+E(mod['name'])+'</a>')
    out.append('</nav>')
    out.append((ROOT/'reference/tutorials.html').read_text())
    out.append('''<h3 id="api-contracts">Read any API signature without guessing</h3>
<p><strong>Inputs:</strong> the C++ signature spells out each parameter’s type and name. <code>std::string_view</code> and spans are temporary views; keep their backing storage alive while the call uses them, including across suspension. An rvalue resource parameter (<code>&amp;&amp;</code>) transfers ownership: pass it with <code>std::move</code> and stop using the moved handle. Const-reference resource arguments borrow the handle.</p>
<p><strong>C ownership:</strong> <code>borrow_…</code> handles are temporary views, not yours to drop. Retained <code>own_…</code> handles need the matching drop function unless transferred to an API call. A pointer alone does not establish ownership: check the WIT declaration. Bare resource inputs transfer ownership; <code>borrow&lt;resource&gt;</code> does not. Returned strings, lists and composite results need their generated free helper after use. The binding-support appendix contains exact helper declarations. Follow the complete examples for paths that suspend or fail.</p>
<p><strong>Results:</strong> <code>option&lt;T&gt;</code> means the value may be absent; test it before access. <code>result&lt;T,E&gt;</code> means success or a typed failure; inspect both layers when nested. C++ uses <code>std::optional</code>/<code>std::expected</code>; C uses generated structs with discriminants and an output pointer for many composite values. Read only the selected union member. A boolean can be a query result rather than an error indicator: read that function’s description. A void return promises no application-level result, not immunity from a host trap.</p>
<p><strong>Async:</strong> C++ <code>wit::Task</code> calls must be awaited in a supported callback. C returns a subtask status and completes output storage later: keep output arguments and required state alive until completion, handle immediate return as well as suspension, resume through the matching callback and finish the export once. Never block inside a handler. See <a href="#concepts-async">the async walkthrough</a>.</p>
<p><strong>Permissions and unspecified behavior:</strong> command nodes, host capability grants and gameplay authority are separate checks. Register and enforce your command permission even if a setter is callable. Capability requirements are listed where the pinned contract establishes them; absence of a listed permission does not prove unrestricted host behavior. Units, ranges, thread safety, failure policies and persistence are not inferred from a function name. Where upstream provides no additional contract, the declaration and module notes are the documented limit.</p>''')
    for mod in data['modules']:
        name=mod['name']; guide=guides[name]
        out.append('<h3 id="api-module-'+name+'">'+E(guide['title'])+' <small>('+E(name)+')</small></h3>')
        out.append('<p>'+E(guide['intro'])+'</p>')
        out.append('<h4>Start here</h4><ol>'+''.join('<li>'+E(x)+'</li>' for x in guide['steps'])+'</ol>')
        out.append('<p><strong>Watch for:</strong> '+E(guide['pitfalls'])+'</p>')
        if guide.get('related'):out.append('<p>Worked example: <a href="#'+guide['related']+'">'+E(guide.get('related_label','Open the recipe'))+'</a>.</p>')
        syms=[x for x in data['symbols'] if x['module']==name]
        out.append('<p class="muted">'+str(len(syms))+' declarations. Expand only the calls or types you need.</p>')
        for sym in syms:
            title=(sym['resource']+'.' if sym['resource'] else '')+sym['name']
            badge='async function' if sym.get('async') else sym['kind']
            out.append('<details class="api-symbol" id="'+sym['id']+'" data-api-names="'+E(' '.join([sym['name'],sym.get('c_name',''),sym.get('cpp_name','')]))+'" data-api-symbol><summary><strong>'+E(title)+'</strong> <span class="muted">'+badge+'</span></summary><div class="api-symbol-body">')
            if sym['docs']:out.append('<p class="api-description">'+E(sym['docs']).replace('\n','<br>')+'</p>')
            else:out.append('<p class="muted">Upstream supplies no prose for this declaration. Read the module workflow and the contract below; behavior beyond the declared interface is not assumed.</p>')
            if sym['id'] in notes:out.append('<p><strong>Practical note:</strong> '+E(notes[sym['id']])+'</p>')
            out.append('<p><a href="https://github.com/Pumpkin-MC/pumpkin-plugin-wit/blob/'+version['wit_commit']+'/v0.2/'+sym['source']+'#L'+str(sym['line'])+'">Pinned upstream contract</a></p>')
            if sym['kind']=='function':
                out.append('<p><strong>C++ path:</strong> <code>'+E(sym['cpp_name'])+'</code>. <strong>C symbol:</strong> <code>'+E(sym['c_name'])+'</code>.</p>')
                if sym['module'] in ('plugin','metadata','gametest-callbacks'): out.append('<p><strong>Host callback:</strong> the host invokes this export. Implement it through the public plugin wrappers; do not call it as a server service.</p>')
                out.append('<p><strong>Execution:</strong> '+('may suspend; use co_await in C++ or the C subtask/callback flow.' if sym.get('async') else 'synchronous at this API boundary; no co_await for this call.')+' <a href="#api-contracts">Input, output and ownership rules</a>.</p>')
            if sym['kind']=='function':
                if sym['resource'] and sym['name']!='constructor' and not re.search(r':\s*static\s+func',sym['wit']):
                    out.append('<p><strong>Receiver:</strong> call this on a '+E(sym['resource'])+' resource. C passes its borrowed handle as self; C++ calls the method on the resource object.</p>')
                out.append(parameters(sym,index))
            out.append('<div class="code-pair"><div class="code-head"><div class="code-tabs" role="tablist" aria-label="Signature language"><button class="code-tab is-active" role="tab" data-lang="c" aria-selected="true">C</button><button class="code-tab" role="tab" data-lang="cpp" aria-selected="false">C++</button></div><span class="code-file">'+E(name)+' · '+E(title)+'</span><button class="copy-btn" data-copy type="button"><span>Copy</span></button></div>')
            for lang in ['c','cpp']:
                signature=sym.get(lang,'')
                if not signature: signature='// No separate generated '+('C++' if lang=='cpp' else 'C')+' declaration matched. Use the WIT contract below.'
                out.append('<div class="code-pane" data-lang="'+lang+'"'+(' hidden' if lang=='cpp' else '')+'><pre><code class="language-'+lang+'">'+E(signature)+'</code></pre></div>')
            out.append('</div><details><summary>Language-neutral contract and type links</summary><pre class="api-wit"><code>'+linktypes(sym['wit'],name,index)+'</code></pre></details></div></details>')
    out.append('<h3 id="api-binding-support">Binding support and wrapper headers</h3><p>These generated helpers implement strings, lists, resource cleanup and async machinery. They are separate from gameplay calls. Search an exact name, copy the declaration, and follow the ownership walkthrough. The full wrapper headers also define callback types, plugin registration and C++ convenience functions.</p>')
    for filename in ['pumpkin_api.h','pumpkin_api.hpp']:
        out.append('<details class="api-support"><summary>'+filename+' — full public wrapper</summary><pre data-title="'+filename+'"><code>'+E((SNAP/filename).read_text())+'</code></pre></details>')
    out.append('<details class="api-support"><summary>C generated support declarations</summary><pre data-title="plugin.h support"><code>'+E(data['support'])+'</code></pre></details>')
    out.append('</section>')
    return '\n'.join(out)

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--write-inventory',action='store_true');parser.add_argument('--check',action='store_true');parser.add_argument('--html',action='store_true');args=parser.parse_args()
    version=json.loads((ROOT/'reference/version.json').read_text())
    for file,digest in version['sha256'].items():
        if hashlib.sha256((SNAP/file).read_bytes()).hexdigest()!=digest:sys.exit('Snapshot hash mismatch: '+file)
    data=extract()
    # Non-extern support includes lifecycle return functions and generated
    # cleanup helpers. Keep exact declarations, including original comments.
    c=(SNAP/'plugin.h').read_text();pos=c.find('// Helper Functions')
    # Every non-extern C function declaration, plus async preamble, is retained.
    support=[];cm=mask(c)
    for m in re.finditer(r'^[ \t]*(?!extern\b)(?:[\w]+[ \t*]+)+\w+\s*\([^;{}]*\)\s*;',cm,re.M):
        support.append(c[m.start():m.end()].strip())
    data['support']=c[c.index('typedef struct plugin_string_t'):c.index('typedef uint8_t pumpkin_plugin_logging_level_t')]+'\n\n'+'\n\n'.join(support)
    serialized=json.dumps(data,indent=2,ensure_ascii=False)+'\n';inventory=ROOT/'reference/inventory.json'
    changed=not inventory.exists() or inventory.read_text()!=serialized
    if changed:
        previous=json.loads(inventory.read_text()) if inventory.exists() else {'symbols':[]}
        old={s['id']:s for s in previous['symbols']};new={s['id']:s for s in data['symbols']}
        groups={'Added':set(new)-set(old),'Removed':set(old)-set(new),'Changed':{key for key in set(old)&set(new) if old[key]!=new[key]}}
        for label,ids in groups.items():
            if ids:
                print(label+': '+str(len(ids)),file=sys.stderr)
                for id_ in sorted(ids):print('  '+id_,file=sys.stderr)
    if args.write_inventory:inventory.write_text(serialized)
    elif changed:sys.exit('API inventory changed. Review snapshot and run python3 scripts/api-reference.py --write-inventory.')
    if data['unmatched']: sys.exit('Unmapped function declarations: '+repr(data['unmatched']))
    if args.html:print(render(data))
    else: print(f'{len(data["modules"])} interfaces/worlds; {len(data["symbols"])} public declarations; {len(data["unmatched"])} function mappings require review')
    if data['unmatched'] and not args.html:
        for row in data['unmatched'][:35]:print(row)
if __name__=='__main__':main()
