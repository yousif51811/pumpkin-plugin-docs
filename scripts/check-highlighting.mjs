import assert from 'node:assert/strict';
import {highlightCode, highlightBlocks} from './highlight.mjs';

const entities = {'&amp;':'&','&lt;':'<','&gt;':'>','&quot;':'"','&#x27;':"'",'&#39;':"'"};
const plain = html => html.replace(/<[^>]*>/g, '').replace(/&(?:amp|lt|gt|quot|#x27|#39);/g, x => entities[x]);
const encode = text => text.replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;');

// Lexing must never change copied source, even for raw strings, non-breaking
// spaces, HTML-like text and text that itself resembles an HTML entity.
const cpp = '// note\n#include <string>\nconst auto text = R"tag(<script>&lt; </script>)tag";\nreturn call(42);';
const colored = highlightCode(encode(cpp), 'cpp');
assert.equal(plain(colored), cpp);
for (const type of ['comment','keyword','string','function','number'])
  assert.ok(colored.includes(`token ${type}`), `Missing C++ ${type} color`);
assert.ok(!colored.includes('<script>'));

// WIT type links may start/end inside a token (including a whole comment).
const wit = 'value: option&lt;<a href="#api-common-position">position</a>&gt;; // <a href="#api-common-position">position</a>\n';
const linked = highlightCode(wit, 'wit');
assert.equal(plain(linked), 'value: option<position>; // position\n');
assert.equal((linked.match(/href="#api-common-position"/g) || []).length, 2);
assert.ok(linked.includes('token builtin'));
assert.ok(linked.includes('token comment'));
assert.throws(() => highlightCode('<img src="x">','cpp'), /Unexpected markup/);

const blocks = highlightBlocks('<pre><code data-src="test.c">return 1;</code></pre>'+
  '<pre><code class="language-cpp">co_return 2;</code></pre>'+
  '<pre data-title="Terminal"><code>echo "$HOME"</code></pre>'+
  '<pre data-title="pumpkin.toml"><code>[plugins]\nenabled = true</code></pre>'+
  '<pre data-title="Folder layout"><code>examples/</code></pre>');
assert.equal(blocks.count,4);
for (const lang of ['c','cpp','bash','toml']) assert.ok(blocks.html.includes(`language-${lang}`));
assert.ok(blocks.html.includes('<code>examples/</code>'));
assert.equal(plain(blocks.html), 'return 1;co_return 2;echo "$HOME"[plugins]\nenabled = trueexamples/');
console.log('Syntax highlighting preserves source, escaping, linked WIT types and language detection.');
