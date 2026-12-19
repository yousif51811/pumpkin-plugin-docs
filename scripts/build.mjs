#!/usr/bin/env node
// Builds the single-file docs page.
//
//   node scripts/build.mjs
//
// Reads src/index.html, finds every `<code data-src="..."></code>` placeholder,
// and embeds the (HTML-escaped) contents of that file from the repo. This keeps
// the code shown on the page byte-for-byte identical to examples/, which is
// what scripts/verify.sh compiles.
//
// It also fails if an example source file is not shown anywhere on the page,
// so adding an example without documenting it is caught immediately.

import { highlightBlocks } from "./highlight.mjs";
import { execFileSync } from "node:child_process";
import { readFileSync, writeFileSync, existsSync, readdirSync, statSync } from "node:fs";
import { dirname, resolve, relative, sep } from "node:path";
import { fileURLToPath } from "node:url";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const templatePath = resolve(root, "src/index.html");
const outPath = resolve(root, "index.html");

const reference = execFileSync("python3", [resolve(root, "scripts/api-reference.py"), "--html"], { encoding: "utf8", maxBuffer: 64 * 1024 * 1024 });
const sourceTemplate = readFileSync(templatePath, "utf8");
if (!sourceTemplate.includes("<!-- API_REFERENCE -->")) throw new Error("Missing API reference insertion point");
const template = sourceTemplate.replace("<!-- API_REFERENCE -->", () => reference);

function escapeHtml(text) {
  return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
}

const referenced = new Set();
const missing = [];
let embeds = 0;

const html = template.replace(/<code data-src="([^"]+)"><\/code>/g, (_, rel) => {
  referenced.add(rel);
  const file = resolve(root, rel);
  if (!existsSync(file)) {
    missing.push(rel);
    return "";
  }
  embeds += 1;
  const source = readFileSync(file, "utf8").replace(/\s+$/, "");
  return `<code data-src="${rel}">${escapeHtml(source)}</code>`;
});

if (missing.length > 0) {
  console.error("Missing files referenced by src/index.html:");
  for (const rel of missing) console.error("  - " + rel);
  process.exit(1);
}

// Every C/C++ source under examples/ should be shown in the docs at least once.
function walk(dir, out = []) {
  for (const entry of readdirSync(dir)) {
    const full = resolve(dir, entry);
    if (statSync(full).isDirectory()) {
      if (entry === "build") continue;
      walk(full, out);
    } else if (/\.(c|cpp)$/.test(entry)) {
      out.push(relative(root, full).split(sep).join("/"));
    }
  }
  return out;
}

const exampleFiles = [...walk(resolve(root, "examples")), ...walk(resolve(root, "reference/snippets"))].sort();
const undocumented = exampleFiles.filter((f) => !referenced.has(f));
if (undocumented.length > 0) {
  console.error("These example source files are not embedded in src/index.html:");
  for (const rel of undocumented) console.error("  - " + rel);
  process.exit(1);
}

const highlighted = highlightBlocks(html);
writeFileSync(outPath, highlighted.html);
const kb = (Buffer.byteLength(highlighted.html, "utf8") / 1024).toFixed(1);
console.log(`Built index.html (${kb} KB)`);
console.log(`  ${highlighted.count} syntax-highlighted code blocks`);
console.log(`  ${embeds} source embeds covering ${exampleFiles.length} example files`);
