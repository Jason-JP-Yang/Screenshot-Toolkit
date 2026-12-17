// Builds the website's pages of the guide from docs/wiki: every page listed in docs/wiki/README.md becomes a page of
// the site, under wiki/ for using the program and developers/ for working on it, laid out with the head, navigation,
// and footer of that section's index page. Also writes the indexes' lists, sitemap.xml, and llms-full.txt, the whole
// guide in one file for language models. Run it after changing the wiki:
//   node scripts/site.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const WIKI = path.join(root, 'docs/wiki'), WEB = path.join(root, 'docs/web');
const SITE = 'https://screenshot-toolkit.jason-yang.top';
const REPO = 'https://github.com/Jason-JP-Yang/Screenshot-Toolkit';
const AUTHOR = { '@type': 'Person', name: 'Jason-JP-Yang', url: 'https://github.com/Jason-JP-Yang' };
// The README's demos are large animations; a page of the site shows the website demo's still instead.
const STILLS = { 'demo-capture.avif': 'capture.jpg', 'demo-scrolling.avif': 'scrolling.jpg', 'demo-editing.avif': 'editing.jpg' };
const SECTIONS = { wiki: { name: 'Wiki', heading: 'Using Screenshot Toolkit' }, developers: { name: 'Developers', heading: 'Developing Screenshot Toolkit' } };

const esc = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
const plain = (html) => html.replace(/<[^>]+>/g, '').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&amp;/g, '&').replace(/\s+/g, ' ').trim();
const slug = (text) => plain(text).toLowerCase().replace(/[^\w\s-]/g, '').trim().replace(/\s/g, '-');
const dateOf = (file) => {
  try { return execFileSync('git', ['log', '-1', '--format=%cs', '--', file], { cwd: root, encoding: 'utf8' }).trim() || null; } catch { return null; }
};
const clip = (text, n) => (text.length <= n ? text : `${text.slice(0, text.lastIndexOf(' ', n - 1))}…`);

// The pages, in the README's order, each in the section its list is under.
const pages = [];
{
  let section = null;
  for (const line of fs.readFileSync(path.join(WIKI, 'README.md'), 'utf8').split(/\r?\n/)) {
    const h = line.match(/^##\s+(.*)/);
    if (h) section = Object.keys(SECTIONS).find((k) => SECTIONS[k].heading === h[1].trim()) || null;
    const item = line.match(/^-\s+\[([^\]]+)\]\(([\w-]+)\.md\)/);
    if (item && section) pages.push({ title: item[1], file: item[2], section, url: `/${section}/${item[2]}/` });
  }
}
const pageOf = (file) => pages.find((p) => p.file === file);

// ---------------------------------------------------------------- Markdown, as far as the wiki uses it
function render(md, page) {
  const rel = (to) => {
    const r = path.posix.relative(page.url, to.split('#')[0]);
    return (r ? `${r}/` : './') + (to.includes('#') ? `#${to.split('#')[1]}` : '');
  };
  const href = (target) => {
    if (/^(https?:|mailto:|#)/.test(target)) return target;
    const [file, hash] = target.split('#');
    const resolved = path.posix.normalize(path.posix.join('docs/wiki', file));
    if (resolved === 'docs/wiki/README.md') return rel(`/${page.section}/${hash ? `#${hash}` : ''}`);
    if (resolved === 'README.md') return `${REPO}#readme`;
    const m = resolved.match(/^docs\/wiki\/([\w-]+)\.md$/);
    if (m && pageOf(m[1])) return rel(`${pageOf(m[1]).url}${hash ? `#${hash}` : ''}`);
    return `${REPO}/blob/main/${resolved}${hash ? `#${hash}` : ''}`;
  };
  const asset = (src) => {
    const name = path.posix.basename(src);
    if (STILLS[name]) return { src: rel('/media/').replace(/\/$/, '') + `/${STILLS[name]}`, w: 1600, h: 1000 };
    return { src: `${REPO}/raw/main/${path.posix.normalize(path.posix.join('docs/wiki', src))}` };
  };
  const inline = (s) => {
    const codes = [];
    s = s.replace(/`([^`]+)`/g, (_, c) => { codes.push(`<code>${esc(c)}</code>`); return `\u0000${codes.length - 1}\u0000`; });
    s = esc(s).replace(/&lt;(\/?)kbd&gt;/g, '<$1kbd>');
    s = s.replace(/!\[([^\]]*)\]\(([^)\s]+)\)/g, (_, alt, src) => { const a = asset(src); return `<img src="${a.src}" alt="${alt}" loading="lazy">`; });
    s = s.replace(/\[([^\]]+)\]\(([^)\s]+)\)/g, (_, text, target) => {
      const to = href(target.replace(/&amp;/g, '&'));
      return `<a href="${esc(to)}"${/^https?:/.test(to) ? ' rel="noopener"' : ''}>${text}</a>`;
    });
    s = s.replace(/\*\*([^*]+)\*\*/g, '<strong>$1</strong>');
    s = s.replace(/(^|[^\w*])\*([^*\s][^*]*?)\*(?![\w*])/g, '$1<em>$2</em>');
    s = s.replace(/(^|[^\w])_([^_\s][^_]*?)_(?!\w)/g, '$1<em>$2</em>');
    return s.replace(/\u0000(\d+)\u0000/g, (_, i) => codes[Number(i)]);
  };
  const lines = md.split(/\r?\n/);
  const out = [], ids = new Set();
  let title = page.title, description = '';
  const starts = (l) => /^(```|#{1,6}\s|\||>|<p\b|<!--|\s*([-*]|\d+\.)\s)/.test(l);
  for (let i = 0; i < lines.length;) {
    const line = lines[i];
    if (!line.trim() || /^<!--/.test(line) || /^\[(Wiki|Back to the project)\]\(/.test(line.trim())) { i++; continue; }
    let m;
    if ((m = line.match(/^```(\w*)/))) {
      const code = [];
      for (i++; i < lines.length && !/^```\s*$/.test(lines[i]); i++) code.push(lines[i]);
      i++;
      out.push(`<pre><code${m[1] ? ` class="lang-${m[1]}"` : ''}>${esc(code.join('\n'))}</code></pre>`);
    } else if ((m = line.match(/^(#{1,6})\s+(.*)/))) {
      i++;
      if (m[1].length === 1) { title = plain(inline(m[2])); continue; }
      let id = slug(m[2]), k = 1;
      while (ids.has(id)) id = `${slug(m[2])}-${k++}`;
      ids.add(id);
      out.push(`<h${m[1].length} id="${id}">${inline(m[2])}</h${m[1].length}>`);
    } else if (line.startsWith('|') && /^\|?\s*:?-{2,}/.test(lines[i + 1] || '')) {
      const cells = (l) => l.trim().replace(/^\|/, '').replace(/\|$/, '').split('|').map((c) => inline(c.trim()));
      const head = cells(line);
      const rows = [];
      for (i += 2; i < lines.length && lines[i].startsWith('|'); i++) rows.push(cells(lines[i]));
      out.push(`<div class="table"><table><thead><tr>${head.map((c) => `<th>${c}</th>`).join('')}</tr></thead><tbody>${
        rows.map((r) => `<tr>${r.map((c) => `<td>${c}</td>`).join('')}</tr>`).join('')}</tbody></table></div>`);
    } else if (line.startsWith('>')) {
      const body = [];
      for (; i < lines.length && lines[i].startsWith('>'); i++) body.push(lines[i].replace(/^>\s?/, ''));
      const note = /^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]/.test(body[0]);
      const text = inline((note ? body.slice(1) : body).join(' ').trim());
      out.push(note ? `<aside class="note"><p>${text}</p></aside>` : `<blockquote><p>${text}</p></blockquote>`);
    } else if (/^<p\b/.test(line)) {
      const block = [];
      for (; i < lines.length; i++) { block.push(lines[i]); if (lines[i].includes('</p>')) { i++; break; } }
      for (const img of block.join(' ').matchAll(/<img\s[^>]*>/g)) {
        const src = img[0].match(/src="([^"]+)"/)[1], alt = (img[0].match(/alt="([^"]*)"/) || [])[1] || '';
        const a = asset(src);
        out.push(`<figure><img src="${a.src}" alt="${alt}"${a.w ? ` width="${a.w}" height="${a.h}"` : ''} loading="lazy" decoding="async"></figure>`);
      }
    } else if ((m = line.match(/^\s*([-*]|\d+\.)\s+/))) {
      const ordered = /\d/.test(m[1]), items = [];
      while (i < lines.length && /^\s*([-*]|\d+\.)\s+/.test(lines[i])) {
        let text = lines[i].replace(/^\s*([-*]|\d+\.)\s+/, '');
        for (i++; i < lines.length && /^\s{2,}\S/.test(lines[i]) && !/^\s*([-*]|\d+\.)\s+/.test(lines[i]); i++) text += ` ${lines[i].trim()}`;
        items.push(`<li>${inline(text)}</li>`);
      }
      out.push(`<${ordered ? 'ol' : 'ul'}>${items.join('')}</${ordered ? 'ol' : 'ul'}>`);
    } else {
      const para = [];
      for (; i < lines.length && lines[i].trim() && !starts(lines[i]); i++) para.push(lines[i].trim());
      if (!para.length) { para.push(line.trim()); i++; }
      const html = inline(para.join(' '));
      if (!description) description = clip(plain(html), 158);
      out.push(`<p>${html}</p>`);
    }
  }
  return { title, description, html: out.join('\n') };
}

// ---------------------------------------------------------------- pages
const templates = {};
const templateOf = (section) => {
  if (templates[section]) return templates[section];
  const index = fs.readFileSync(path.join(WEB, section, 'index.html'), 'utf8');
  // One level deeper than the index: every relative address gains a step up.
  const deeper = (s) => s
    .replace(/\b(href|src)="(?!https?:|#|\/|mailto:|data:)([^"]*)"/g, (_, a, v) => `${a}="../${v.startsWith('./') ? v.slice(2) : v}"`)
    .replace(/'\.\.\/assets\//g, "'../../assets/")
    .replace(' aria-current="page"', '');
  const head = index.slice(0, index.indexOf('<main>'));
  const tail = index.slice(index.indexOf('</main>') + '</main>'.length);
  return (templates[section] = { head: deeper(head), tail: deeper(tail) });
};

function meta({ title, description, url, image, jsonld }) {
  return `<!-- meta -->
<title>${esc(title)}</title>
<meta name="description" content="${esc(description)}">
<link rel="canonical" href="${SITE}${url}">
<meta property="og:type" content="article">
<meta property="og:site_name" content="Screenshot Toolkit">
<meta property="og:title" content="${esc(title)}">
<meta property="og:description" content="${esc(description)}">
<meta property="og:url" content="${SITE}${url}">
<meta property="og:image" content="${SITE}${image}">
<meta name="twitter:card" content="summary_large_image">
<script type="application/ld+json">${JSON.stringify(jsonld)}</script>
<!-- /meta -->`;
}

const llms = [`# Screenshot Toolkit\n\n> A free, open-source screenshot tool for Windows 10 and 11. The full guide, from ${SITE}/wiki/ and ${SITE}/developers/.\n`];
const urls = [{ url: '/', date: dateOf('docs/web/index.html') }];
for (const section of Object.keys(SECTIONS)) urls.push({ url: `/${section}/`, date: dateOf(`docs/web/${section}/index.html`) });

for (const page of pages) {
  const file = path.join(WIKI, `${page.file}.md`);
  const md = fs.readFileSync(file, 'utf8');
  const { title, description, html } = render(md, page);
  const date = dateOf(`docs/wiki/${page.file}.md`);
  const list = pages.filter((p) => p.section === page.section);
  const n = list.indexOf(page), next = list[n + 1];
  const sec = SECTIONS[page.section];
  const rel = (to) => `${path.posix.relative(page.url, to)}/`;
  const jsonld = {
    '@context': 'https://schema.org',
    '@graph': [
      {
        '@type': 'TechArticle', headline: title, description, url: `${SITE}${page.url}`, inLanguage: 'en', image: `${SITE}/media/og.jpg`,
        author: AUTHOR, publisher: AUTHOR, ...(date ? { dateModified: date } : {}),
        isPartOf: { '@type': 'WebSite', name: 'Screenshot Toolkit', url: `${SITE}/` },
        about: { '@type': 'SoftwareApplication', name: 'Screenshot Toolkit', operatingSystem: 'Windows 10, Windows 11', applicationCategory: 'MultimediaApplication' },
      },
      {
        '@type': 'BreadcrumbList',
        itemListElement: [
          { '@type': 'ListItem', position: 1, name: 'Screenshot Toolkit', item: `${SITE}/` },
          { '@type': 'ListItem', position: 2, name: sec.name, item: `${SITE}/${page.section}/` },
          { '@type': 'ListItem', position: 3, name: title, item: `${SITE}${page.url}` },
        ],
      },
    ],
  };
  const t = templateOf(page.section);
  const head = t.head.replace(/<!-- meta -->[\s\S]*?<!-- \/meta -->/, meta({ title: `${title} · Screenshot Toolkit ${sec.name}`, description, url: page.url, image: '/media/og.jpg', jsonld }));
  const body = `<main>
  <section class="page-hero is-doc">
    <div>
      <nav class="crumbs" aria-label="Breadcrumb"><a href="../">${sec.name}</a><span aria-hidden="true">/</span><span>${String(n + 1).padStart(2, '0')}</span></nav>
      <h1 data-split>${esc(title)}</h1>
    </div>
  </section>
  <section class="page-body">
    <article class="doc">
${html}
<p class="doc-edit"><a href="${REPO}/blob/main/docs/wiki/${page.file}.md" rel="noopener">Edit this page on GitHub</a></p>
    </article>
${next ? `    <ol class="doc-list">
      <li><a href="${rel(next.url)}"><span class="doc-no">${String(n + 2).padStart(2, '0')}</span><b>${esc(next.title)}</b><span class="doc-go" aria-hidden="true">→</span></a></li>
    </ol>
` : ''}  </section>
</main>`;
  const outDir = path.join(WEB, page.section, page.file);
  fs.mkdirSync(outDir, { recursive: true });
  fs.writeFileSync(path.join(outDir, 'index.html'), `${head}${body}${t.tail}`);
  urls.push({ url: page.url, date });
  llms.push(`\n---\n\nSource: ${SITE}${page.url}\n\n${md.replace(/^\[(Wiki|Back to the project)\]\([^)]*\)\s*$/m, '').trim()}\n`);
  console.log(`${page.url}  ${title}`);
}

// The indexes list their section's pages, between the markers in each.
for (const section of Object.keys(SECTIONS)) {
  const file = path.join(WEB, section, 'index.html');
  const list = pages.filter((p) => p.section === section).map((p, i) =>
    `      <li><a href="${p.file}/"><span class="doc-no">${String(i + 1).padStart(2, '0')}</span><b>${esc(p.title)}</b><span class="doc-go" aria-hidden="true">→</span></a></li>`).join('\n');
  const html = fs.readFileSync(file, 'utf8').replace(/<!-- pages -->[\s\S]*?<!-- \/pages -->/, `<!-- pages -->\n${list}\n      <!-- /pages -->`);
  fs.writeFileSync(file, html);
}

fs.writeFileSync(path.join(WEB, 'sitemap.xml'), `<?xml version="1.0" encoding="UTF-8"?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">
${urls.map((u) => `  <url><loc>${SITE}${u.url}</loc>${u.date ? `<lastmod>${u.date}</lastmod>` : ''}</url>`).join('\n')}
</urlset>
`);
fs.writeFileSync(path.join(WEB, 'llms-full.txt'), llms.join(''));
console.log(`sitemap.xml  ${urls.length} pages`);
