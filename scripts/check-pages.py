#!/usr/bin/env python3
"""Verify the generated single-file site works at a GitHub Pages project path."""
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urljoin, urlsplit
import re
ROOT=Path(__file__).resolve().parent.parent
BASE='https://yousif51811.github.io/pumpkin-plugin-docs/'
class Assets(HTMLParser):
    def handle_starttag(self,tag,attrs):
        a=dict(attrs)
        assert tag!='base','A base tag can break project-site fragment navigation'
        for key in ('src','href'):
            target=a.get(key,'')
            if not target or target.startswith(('#','data:')):continue
            if key=='href' and tag=='a' and urlsplit(target).scheme:continue
            assert not target.startswith('/'), 'Domain-root asset/link breaks project Pages: '+target
            absolute=urlsplit(urljoin(BASE,target))
            assert absolute.netloc=='yousif51811.github.io', 'Runtime dependency is not embedded: '+target
            assert absolute.path.startswith('/pumpkin-plugin-docs/'), 'Link escapes repository path: '+target
            relative=absolute.path.removeprefix('/pumpkin-plugin-docs/')
            assert relative=='index.html', 'Asset is missing from the single-file Pages artifact: '+target
assert (ROOT/'.nojekyll').is_file(), 'Missing .nojekyll marker'
page=(ROOT/'index.html').read_text();Assets().feed(page)
assert '<!-- API_REFERENCE -->' not in page, 'Site was not built'
assert 'file://' not in ''.join(re.findall(r'<(?:a|script|link|img)\b[^>]*>',page)), 'Local-machine URL in site links'
print('GitHub Pages project-path check passed; index.html and .nojekyll are the complete site artifact.')
