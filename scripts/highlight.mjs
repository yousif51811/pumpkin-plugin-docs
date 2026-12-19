// Build-time syntax highlighting. The generated HTML remains self-contained.
import { createRequire } from 'node:module';
const require = createRequire(import.meta.url);
const Prism = require('../vendor/prism/prism-core.min.js');
for (const language of ['clike', 'c', 'cpp', 'bash', 'toml', 'json']) {
  require(`../vendor/prism/prism-${language}.min.js`);
}
Prism.languages.wit = {
  comment: /\/\/[^\r\n]*|\/\*[\s\S]*?\*\//,
  string: /"(?:\\.|[^"\\])*"/,
  annotation: { pattern: /@\w+/, alias: 'important' },
  keyword: /\b(?:package|world|interface|use|as|import|export|resource|record|variant|enum|flags|type|func|async|static|constructor)\b/,
  builtin: /\b(?:u8|u16|u32|u64|s8|s16|s32|s64|f32|f64|bool|char|string|list|option|result|tuple|borrow|own|future|stream)\b/,
  number: /\b\d+(?:\.\d+)*\b/,
  operator: /->|=/,
  punctuation: /[{}()[\];,:<>.%]/,
};

const escape = text => text.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
const entities = {'&amp;':'&', '&lt;':'<', '&gt;':'>', '&quot;':'"', '&#x27;':"'", '&#39;':"'"};
const decode = text => text.replace(/&(?:amp|lt|gt|quot|#x27|#39);/g, value => entities[value]);

// Type links inside WIT contracts must survive highlighting. Tokenize the whole
// text, then split tokens at link boundaries so spans cannot cross anchor tags.
export function highlightCode(body, language) {
  if (!Prism.languages[language]) throw new Error(`Unknown highlighting language: ${language}`);
  let text = '', active = null;
  const links = [];
  for (const part of body.split(/(<a\b[^>]*>|<\/a>)/g)) {
    if (/^<a\b/.test(part)) {
      if (active) throw new Error('Nested code links');
      active = {start:text.length, tag:part};
    } else if (part === '</a>') {
      if (!active) throw new Error('Unbalanced code link');
      links.push({...active, end:text.length}); active = null;
    } else {
      if (part.includes('<')) throw new Error('Unexpected markup in code before highlighting: '+part.slice(0,250));
      text += decode(part);
    }
  }
  if (active) throw new Error('Unclosed code link');

  const leaves = [];
  let offset = 0;
  function flatten(value, type = '') {
    if (typeof value === 'string') {
      leaves.push({start:offset, end:offset+value.length, type}); offset += value.length;
    } else if (Array.isArray(value)) value.forEach(item => flatten(item, type));
    else flatten(value.content, value.type);
  }
  flatten(Prism.tokenize(text, Prism.languages[language]));
  let result = '', link = 0;
  for (const leaf of leaves) {
    let cursor = leaf.start;
    while (cursor < leaf.end) {
      const current = links[link];
      if (current && cursor === current.start) result += current.tag;
      const end = Math.min(leaf.end, current && current.end > cursor ?
        (current.start > cursor ? current.start : current.end) : leaf.end);
      const content = escape(text.slice(cursor, end));
      result += leaf.type ? `<span class="token ${leaf.type}">${content}</span>` : content;
      cursor = end;
      if (current && cursor === current.end) { result += '</a>'; link += 1; }
    }
  }
  return result;
}

function languageFor(pre, attrs, body) {
  const explicit = attrs.match(/\bclass="[^"]*\blanguage-([\w-]+)/);
  if (explicit) return explicit[1];
  const source = attrs.match(/\bdata-src="([^"]+)"/)?.[1];
  if (source) return source.endsWith('.cpp') ? 'cpp' : 'c';
  const title = pre.match(/\bdata-title="([^"]+)"/)?.[1];
  if (title === 'Terminal') return 'bash';
  if (title?.endsWith('.toml')) return 'toml';
  if (title === 'C++' || title?.endsWith('.hpp')) return 'cpp';
  if (title === 'C' || title?.endsWith('.h') || title === 'plugin.h support') return 'c';
  if (/\bapi-wit\b/.test(pre)) return 'wit';
  // The guide's paired build commands use language tabs but contain shell.
  if (/wasm32-wasip3-clang/.test(body)) return 'bash';
  return null; // folder trees and other plain-text blocks stay plain text
}

export function highlightBlocks(html) {
  let count = 0;
  const result = html.replace(/<pre\b([^>]*)>\s*<code\b([^>]*)>([\s\S]*?)<\/code>\s*<\/pre>/g,
    (_, pre, attrs, body) => {
      const language = languageFor(pre, attrs, body);
      if (!language) return `<pre${pre}><code${attrs}>${body}</code></pre>`;
      const highlighted = highlightCode(body, language);
      const classes = attrs.match(/\bclass="([^"]*)"/);
      if (classes) {
        if (!classes[1].split(/\s+/).includes(`language-${language}`))
          attrs = attrs.replace(classes[0], `class="${classes[1]} language-${language}"`);
      } else attrs += ` class="language-${language}"`;
      count++;
      return `<pre${pre}><code${attrs} data-highlighted="true">${highlighted}</code></pre>`;
    });
  return {html:result, count};
}
