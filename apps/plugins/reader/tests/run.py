#!/usr/bin/env python3
"""Tests the Reader's engine on a PC; the Makefile says how.

Books are made here, so there is nothing to download."""
import argparse, concurrent.futures, html.parser, os, posixpath, random, re, subprocess, sys, tempfile, textwrap, time, urllib.parse, zipfile
from pathlib import Path
from xml.etree import ElementTree

HERE = Path(__file__).resolve().parent
READER = HERE.parent
ROOT = HERE.parents[3]
FIRMWARE = ROOT / 'firmware'
WORDS = ('the a of river lamp quietly under seven strange mountain letters keep “quoted” isn’t '
         'extraordinarily well-known — naïve café Zürich 1984 door, window. Then? No! grey').split()
failures = 0


def check(what, passed, detail=''):
    global failures
    failures += not passed
    print(('ok   ' if passed else 'FAIL ') + what + ('' if passed else f': {detail}'[:600]))


def run(*arguments):
    done = subprocess.run([str(a) for a in arguments], capture_output=True, text=True, errors='replace', timeout=60)
    return done.returncode, done.stdout + done.stderr


def sentence(rng, count):
    return ' '.join(rng.choice(WORDS) for _ in range(count))


def page(body, title='x'):
    return ('<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE html>\n<html xmlns="http://www.w3.org/1999/xhtml">'
            f'<head><title>{title}</title><style>p &gt; a {{ color: red }}</style></head><body>{body}</body></html>')


def make_book(path, chapters, version=3, folder='OEBPS/', method=zipfile.ZIP_DEFLATED, level=6, extra=(), title='A &amp; B', contents=None):
    """chapters: XHTML bodies. contents: (title, link, depth) lines."""
    contents = contents or [(f'Chapter {i + 1}', f'text/c%20{i}.xhtml', 1) for i in range(len(chapters))]
    items = ''.join(f'<item href="text/c%20{i}.xhtml" id="c{i}" media-type="application/xhtml+xml"/>' for i in range(len(chapters)))
    items += '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/><item id="css" href="a.css" media-type="text/css"/>'
    if version == 3:
        items += '<item id="nav" href="nav.xhtml" properties="nav" media-type="application/xhtml+xml"/>'
    package = (f'<opf:package xmlns:opf="http://www.idpf.org/2007/opf"><metadata><dc:title id="t">{title}</dc:title>'
               f'<dc:creator>An Author</dc:creator></metadata><opf:manifest>{items.replace("<item", "<opf:item")}</opf:manifest><opf:spine toc="ncx">'
               + ''.join(f'<opf:itemref idref="c{i}"/>' for i in range(len(chapters))) + '</opf:spine></opf:package>')

    def nested(opening, closing, line):
        text, depth = '', 0
        for name, link, level_ in contents:
            text += closing * max(0, depth - level_ + 1) if depth else ''
            text += opening(level_ > depth) + line(name, link)
            depth = level_
        return text + closing * depth
    ncx = '<ncx><docTitle><text>No</text></docTitle><navMap>' + nested(
        lambda deeper: '<navPoint>', '</navPoint>', lambda n, l: f'<navLabel><text>{n}</text></navLabel><content src="{l}"/>') + '</navMap></ncx>'
    nav, depth = '', 0
    for name, link, level_ in contents:
        nav += '<ol>' if level_ > depth else '</li>' + '</ol></li>' * (depth - level_)
        nav += f'<li><a href="{link}"><span>{name}</span></a>'
        depth = level_
    nav = page('<nav epub:type="landmarks"><ol><li><a href="text/c%200.xhtml">Wrong</a></li></ol></nav>'
               '<nav epub:type="toc"><h1>Contents</h1>' + nav + '</li></ol>' * depth + '</nav>')
    with zipfile.ZipFile(path, 'w', method, compresslevel=level) as z:
        z.writestr('mimetype', 'application/epub+zip', zipfile.ZIP_STORED)
        z.writestr('META-INF/container.xml', f'<container><rootfiles><rootfile full-path="{folder}content.opf"/></rootfiles></container>')
        for name, data in extra:
            z.writestr(name, data)
        z.writestr(folder + 'content.opf', package)
        z.writestr(folder + 'toc.ncx', ncx)
        if version == 3:
            z.writestr(folder + 'nav.xhtml', nav)
        for i, body in enumerate(chapters):
            z.writestr(f'{folder}text/c {i}.xhtml', page(body))


def without_marks(data):
    """Flat text without the marks for style and links."""
    return re.sub(rb'\x03.|\x04.{12}|\x05', b'', data)


def flat_words(data):
    text = without_marks(re.sub(rb'\x02..', b'', data))
    return text.decode('utf-8').split()


# Never drawn: all but the joiners stay out of the drawn text, too.
LEFT_OUT = re.compile('[\u00ad\u200b\u200e\u200f\u202a-\u202e\u2060-\u206f\ufe00-\ufe0f\ufeff]')


def paragraphs(data):
    return [(p[1] & 31, p[2] & 7, without_marks(p[3:]).decode()) for p in data.split(b'\n') if p]


def build(folder):
    binary = folder / 'reader_test'
    sources = [READER / name for name in ('../lib/small_inflate.c', '../lib/ui/ui_utf8.c', 'archive.c', 'clean_text.c', 'hash_table.c', 'xml.c', 'flat_text.c', 'xhtml.c', 'epub.c', 'layout.c', 'plain_text.c', 'lines.c', 'encoding.c', 'words.c', 'paths.c', 'links.c', 'trail.c', 'font_name.c')]
    code, out = run('gcc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all', '-DREADER_HOST_TEST', f'-I{READER}', f'-I{HERE}/host', f'-I{FIRMWARE}/include',
                    '-idirafter', READER.parent,
                    HERE / 'reader_test.c', FIRMWARE / 'common/crc32.c', *sources, '-o', binary)
    if code:
        sys.exit(out)
    return binary


def test_books(binary, folder):
    rng = random.Random(1)
    for name, options in {'epub 3': {}, 'epub 2': {'version': 2}, 'stored': {'method': zipfile.ZIP_STORED},
                          'fast deflate': {'level': 1}, 'best deflate': {'level': 9}, 'no folder': {'folder': ''}}.items():
        bodies = [''.join(f'<p>{sentence(rng, rng.randint(1, 120))}</p>' for _ in range(rng.choice([1, 40, 700]))) for _ in range(5)]
        bodies[2] += '<h2 id="part two">Two</h2><p>after</p>'
        contents = [('One', 'text/c%200.xhtml', 1), ('Two &amp; “more”', 'text/c%202.xhtml#part%20two', 1),
                    ('Inside', 'text/c%203.xhtml', 2), ('Last', './x/../text/c%204.xhtml', 1)]
        out_folder = folder / name.replace(' ', '')
        out_folder.mkdir()
        make_book(out_folder / 'b.epub', bodies, contents=contents, **options)
        code, out = run(binary, 'dump', out_folder / 'b.epub', out_folder)
        lines = [l for l in out.splitlines() if l.startswith('contents')]
        right = (code == 0 and 'title A & B\nauthor An Author\nchapters 5\n' in out and len(lines) == 4
                 and re.fullmatch(r'contents 2 0 [1-9]\d* Two & “more”', lines[1]) and lines[2] == 'contents 3 1 0 Inside'
                 and lines[3] == 'contents 4 0 0 Last' and out.count(' 1\n') >= 5)
        check(f'{name}: title, contents and chapters', right, out)
        for i, body in enumerate(bodies):
            wanted = re.sub(r'<[^>]+>', ' ', body).split()
            got = flat_words((out_folder / f'{i}.flat').read_bytes())
            if got != wanted:
                check(f'{name}: chapter {i} text', False, (got[:20], wanted[:20]))
        offset = int(lines[1].split()[3])
        check(f'{name}: the link to the middle of a chapter', b'Two' in (out_folder / '2.flat').read_bytes()[offset:offset + 12], offset)


def one_chapter(binary, folder, body):
    make_book(folder / 'one.epub', [body])
    run(binary, 'dump', folder / 'one.epub', folder)
    return (folder / '0.flat').read_bytes()


def test_markup(binary, folder):
    def looks(what, body, wanted):
        got = paragraphs(one_chapter(binary, folder, body))
        check(what, got == wanted, got)
    looks('headings, spaces and entities', '<h1>A\n  b</h1><h3>c</h3> <p> x &amp;&#8212;&#x41;&nbsp;y &bogus; &lt;p&gt; a & b</p>',
          [(1, 0, 'A b'), (2, 0, 'c'), (0, 0, 'x &—A\xa0y &bogus; <p> a & b')])
    looks('lists', '<ol><li>a</li><li><p>b</p><ul><li>c</li></ul></li><li>d</li></ol><p>e</p>',
          [(3, 1, '1. a'), (3, 1, '2. b'), (3, 2, '• c'), (3, 1, '3. d'), (0, 0, 'e')])
    looks('no space after a line break', '<p>a <br/>\n  b<br/> c</p>', [(0, 0, 'a\x0bb\x0bc')])
    looks('line breaks, rules and quotes', '<p>a<br/>b</p><hr/><blockquote><p>q</p></blockquote>',
          [(0, 0, 'a\x0bb'), (6, 0, ''), (0, 1, 'q')])
    looks('preformatted text', '<pre>a  b\n\tc</pre><p>d</p>', [(4, 0, 'a  b\x0b    c'), (0, 0, 'd')])
    looks('scripts, comments and CDATA', '<script>if (a < b) x("</p>");</script><p>a<!-- <p>no</p> -- > -->b<![CDATA[<c>]]]></p>', [(0, 0, 'ab<c>]')])
    looks('a bare < in text', '<p>a < b <3 c<d</p>', [(0, 0, 'a < b <3 c')])
    looks('pictures and tables', '<p>a<img alt="A cat" src="x"/>b</p><table><tr><th>1</th><td>2</td></tr></table>',
          [(0, 0, 'a [A cat] b'), (0, 0, '1 · 2')])
    formula = 'd y over d x ' * 35
    looks('a long description of a picture', f'<p><img alt="{formula}"/></p>', [(0, 0, f'[{formula}]')])
    cut = one_chapter(binary, folder, '<p>a<img alt="' + 'é' * 400 + '"/>b</p>').decode()
    check('a description that is cut says so', re.fullmatch('...a \\[é{250,255}…\\] b\n', cut), cut)
    looks('footnote numbers', '<p>word<a epub:type="noteref" href="n.xhtml#1">1</a>, x<sup>2</sup> y<sup><a href="#n">3</a></sup> z<sup><a href="#n">[4]</a></sup></p>',
          [(0, 0, 'word[1], x2 y[3] z[4]')])
    looks('ruby', '<p><ruby>漢<rp>(</rp><rt>かん</rt><rp>)</rp></ruby>字</p>', [(0, 0, '漢(かん)字')])
    looks('tags left open', '<p>a<p>b<b>c<div>d</i></b></div>', [(0, 0, 'a'), (0, 0, 'bc'), (0, 0, 'd')])
    data = one_chapter(binary, folder, '<p>a <b>b <i>c</i></b> d</p>')
    check('bold and italic', data == b'\x02@@a \x03Ab \x03Cc \x03@d\n'.replace(b'a \x03A', b'a \x03A'), data)
    data = one_chapter(binary, folder, '<p>' + 'word ' * 9000 + '</p>')
    check('a very long paragraph is split', max(map(len, data.split(b'\n'))) < 4400 and len(flat_words(data)) == 9000)


def text_hash(text):
    value = 2166136261
    for byte in text.encode():
        value = (value ^ byte) * 16777619 & 0xffffffff
    return value or 1


def test_fonts(folder):
    binary = folder / 'fonts_test'
    code, out = run('gcc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-DREADER_HOST_TEST', f'-I{HERE}/fonts_host', f'-I{READER}', f'-I{READER.parent}', HERE / 'fonts_test.c',
                    READER / 'fonts.c', READER / 'font_name.c', READER / 'xml.c', READER / 'clean_text.c', READER.parent / 'lib/char_stand_in.c', READER.parent / 'lib/ui/ui_utf8.c', '-o', binary)
    if not code:
        code, out = run(binary)
    check('widths that are kept, and stand-ins for what a font lacks', not code, out[-600:])


def test_stand_ins(binary, folder):
    one_chapter(binary, folder, '<p>' + 'well — so… ' * 400 + '</p>')
    code, out = run(binary, 'stand-ins', folder / '0.flat', 128, 160, 0, folder / 'text')
    shown = (folder / 'text').read_text().split()
    check('stand-ins in the lines drawn', code == 0 and shown == ['well', '--', 'so...'] * 400, (out, shown[:20]))


def bdf_picture(font, text):
    """The text in a .bdf font, as reader_test's font-name prints it"""
    source = font.read_text(encoding='latin-1')
    ascent, descent = (int(re.search(rf'^FONT_{end} (\d+)$', source, re.M)[1]) for end in ('ASCENT', 'DESCENT'))
    lines = [''] * (ascent + descent)
    for letter in text:
        advance, width, height, left, bottom, bitmap = re.search(
            rf'^ENCODING {ord(letter)}\n(?:SWIDTH.*\n)?DWIDTH (\d+) .*\nBBX (\d+) (\d+) (-?\d+) (-?\d+)\nBITMAP\n([0-9A-Fa-f\n]*)ENDCHAR',
            source, re.M).groups()
        advance, width, height, left, bottom = map(int, (advance, width, height, left, bottom))
        advance, left = advance - min(left, 0), max(left, 0)      # as convbdf does
        glyph = [f'{int(row, 16):0{4 * len(row)}b}'[:width] for row in bitmap.split()]
        top = ascent - bottom - height
        for y in range(len(lines)):
            row = glyph[y - top] if 0 <= y - top < height else ''
            lines[y] += ''.join('#' if 0 <= x - left < len(row) and row[x - left] == '1' else '.' for x in range(advance))
    return lines


def test_font_names(binary, folder):
    convert = folder / 'convbdf'
    code, out = run('gcc', '-w', ROOT / 'tools/convbdf.c', '-o', convert)
    for name, text in (('15-Adobe-Century', 'Century'), ('28-Adobe-Century', 'Century'), ('14-Terminus', 'Terminus')):
        font = folder / 'font.fnt'
        run(convert, '-f', '-o', font, ROOT / f'fonts/{name}.bdf')
        code, out = run(binary, 'font-name', font, text)
        check(f'{name} in its own letters', not code and out.split() == bdf_picture(ROOT / f'fonts/{name}.bdf', text), out)
    font.write_bytes(font.read_bytes()[:2000])
    check('no name from a damaged font', run(binary, 'font-name', font, 'Terminus')[0] == 1)


PICTURE = str(0xffffffff)


def test_pictures(binary, folder):
    def looks(what, body, wanted):
        """wanted: (text, file) of each picture that opens"""
        data = one_chapter(binary, folder, body)
        out = run(binary, 'links', folder / '0.flat', 240, 320)[1]
        got = [line.rsplit(' ', 3)[:3] for line in out.splitlines() if line != '--']
        check(what, [g for g in got if g[2] == PICTURE] == [[text, str(text_hash(file)), PICTURE] for text, file in wanted], out)
        return data
    data = looks('a picture', '<p>a <img src="../p/x%201.PNG" alt="A map"/>, b</p>', [('[A map]', 'OEBPS/p/x 1.PNG')])
    check('a picture is a link only up to its bracket', re.fullmatch(rb'\x02@@a \x04.{12}\[A map\]\x05 , b\n', data), data)
    looks('pictures side by side', '<img src="a.jpg" alt="1"/><img alt="2" src="b.gif"/>', [('[1]', 'OEBPS/text/a.jpg'), ('[2]', 'OEBPS/text/b.gif')])
    data = looks('pictures that stay as text', '<img src="x/Cover.jpg" alt="1"/><img src="a.svg" alt="2"/><img src="https://x.org/a.png" alt="3"/><img alt="4"/><img src="a.png" alt=""/>', [])
    check('their descriptions are there', all(b'[%d]' % i in data for i in (1, 2, 3, 4)), data)
    looks('a picture in a link keeps the link', '<a href="#b"><img src="a.png" alt="1"/> x</a><img src="c.png" alt="2"/>', [('[2]', 'OEBPS/text/c.png')])


def test_unpacking_pictures(binary, folder):
    book, content = folder / 'pictures.epub', random.Random(1).randbytes(70000)
    make_book(book, ['<p>x</p>'], extra=[('OEBPS/p/a.png', content), ('OEBPS/p/b.jpg', content[:9])])
    for name, wanted in ('OEBPS/p/a.png', content), ('OEBPS/p/b.jpg', content[:9]):
        code, out = run(binary, 'picture', book, folder, text_hash(name))
        written = folder / ('picture' + name[-4:])
        check(f'unpacks {name}', not code and written.read_bytes() == wanted, out)
    check('a picture that is missing', run(binary, 'picture', book, folder, 5)[0] == 1)


def test_links(binary, folder):
    def looks(what, body, wanted, width=240):
        """wanted: (text, file, id, is a note) of each link"""
        one_chapter(binary, folder, body)
        code, out = run(binary, 'links', folder / '0.flat', width, 320)
        got = [line.rsplit(' ', 3) for line in out.splitlines() if line != '--']
        hashes = [[text, str(text_hash(file)), str(text_hash(name) if name else 0), str(int(note))] for text, file, name, note in wanted]
        check(what, not code and got == hashes, out)
    here = 'OEBPS/text/c 0.xhtml'
    looks('a note in the same file', '<p>word<sup><a href="#n1">1</a></sup> on</p>', [('[1]', here, 'n1', True)])
    looks('a number raised within its link', '<p>word<a href="n.xhtml#n1"><sup>1</sup></a> on</p>', [('[1]', 'OEBPS/text/n.xhtml', 'n1', True)])
    looks('a link in words', '<p>See <a href="../a%20b/c.xhtml">chapter <i>two</i></a> and on</p>', [('chapter two', 'OEBPS/a b/c.xhtml', '', False)])
    looks('an id with an accent', '<p><a href="x.xhtml#caf%C3%A9">*</a></p>', [('*', 'OEBPS/text/x.xhtml', 'café', True)])
    looks('two links side by side', '<p>a<a href="#b">b</a><a href="#c">c</a>d</p>', [('b', here, 'b', False), ('c', here, 'c', False)])
    looks('links out of the book, and none at all', '<p><a href="https://x.org/#a">a</a> <a href="mailto:x">b</a> <a id="c">c</a> <a href="#">d</a> <a href="">e</a></p>', [])
    looks('a link around paragraphs', '<a href="#b"><p>one</p><p>two</p></a><p>three</p>', [('one', here, 'b', False), ('two', here, 'b', False)])
    looks('a link that is never closed', '<p>a <a href="#b">b</p><p>c</p>', [('b', here, 'b', False), ('c', here, 'b', False)])
    data = one_chapter(binary, folder, '<p>a <a href="#b">b</a> c</p>')
    check('the spaces around a link are not part of it', re.fullmatch(rb'\x02@@a \x04.{12}b\x05 c\n', data), data)
    code, out = run(binary, 'trail')
    check('the place to save after following links', not code, out)
    data = one_chapter(binary, folder, '<p><a href="#b">open</a> <a href="#c">' + 'word ' * 200 + '</p><p>free</p>')
    check('a link that is never closed ends', data.count(b'\x04') == 2 and b'@@free' in data, data[-60:])
    one_chapter(binary, folder, ''.join(f'<p>{"山" * (i % 40)}<a href="#b">{"水火" * (i % 23 + 1)}</a>{"木" * 30}</p>' for i in range(300)) + '<p>' + '<a href="#b">one</a><br/>two<br/>' * 200 + '</p>')
    for width in (50, 128):
        code, out = run(binary, 'links', folder / '0.flat', width, 60)
        check(f'no link from the page before, {width} wide', not code, out[-200:])
    # Marks between a space and a Chinese character don't end the line there.
    counts = []
    for word in ('火', '<i>火</i>', '<a href="#b">火</a>'):
        one_chapter(binary, folder, ('<p>' + f'山水 {word}木金 ' * 50 + '</p>') * 20)
        counts.append(run(binary, 'pages', folder / '0.flat', 50, 60, 0, folder / 'text')[1])
    check('marks before a Chinese character change no line', len(set(counts)) == 1, counts)
    # Long links go on over lines and pages; each page has to know them.
    rng = random.Random(5)
    body = ''.join(f'<p>{sentence(rng, 20)} <a href="#x{i}">{sentence(rng, rng.choice([1, 9, 200]))}</a> {sentence(rng, 5)}</p>' for i in range(60))
    one_chapter(binary, folder, body)
    for width in (40, 128, 240):
        code, out = run(binary, 'links', folder / '0.flat', width, 160)
        targets = [line.split()[-2] for line in out.splitlines() if line != '--']
        once = [t for t, before in zip(targets, [None] + targets) if t != before]
        check(f'links over lines and pages, {width} wide', not code and once == [str(text_hash(f'x{i}')) for i in range(60)], out)


def test_results(binary, folder):
    make_book(folder / 'drm.epub', ['<p>a</p>'], extra=[('META-INF/rights.xml', '<x/>')])
    check('a protected book is named as one', 'result 2' in run(binary, 'dump', folder / 'drm.epub', folder)[1])
    (folder / 'no.epub').write_bytes(b'hello' * 100)
    check('a file that is no book', 'result 1' in run(binary, 'dump', folder / 'no.epub', folder)[1])


def set_claimed_size(path, name, size):
    """Changes the unpacked size that the zip file's directory gives."""
    data = bytearray(path.read_bytes())
    at = data.rindex(b'PK\x01\x02', 0, data.rindex(name.encode()))
    data[at + 24:at + 28] = size.to_bytes(4, 'little')
    path.write_bytes(data)


def test_limits(binary, folder):
    notice = 'The text ends here'
    def unpack(body, size=None):
        make_book(folder / 'limit.epub', [body])
        if size:
            set_claimed_size(folder / 'limit.epub', 'text/c 0.xhtml', size)
        run(binary, 'dump', folder / 'limit.epub', folder)
        return (folder / '0.flat').read_bytes()
    data = unpack('<p>' + 'word ' * 400000 + '</p>', 1000)
    check('a chapter larger than it claims stops there and says so', len(data) < 1500 and notice in data.decode(), len(data))
    data = unpack('<p>' + 'word ' * 1800000 + '</p>')
    check('a chapter over the limit is refused and says so', len(data) < 200 and notice in data.decode(), len(data))
    make_book(folder / 'many.epub', ['<p>a</p>'] * 5000)
    began = time.monotonic()
    out = run(binary, 'dump', folder / 'many.epub', folder)[1]
    check(f'5000 chapters: cut to 3800 ({time.monotonic() - began:.1f} s)', 'chapters 3800' in out and 'contents 3799' in out, out)
    make_book(folder / 'latin.epub', ['<p>caf\xe9</p>'])
    with zipfile.ZipFile(folder / 'latin.epub') as old, zipfile.ZipFile(folder / 'latin2.epub', 'w') as new:
        for name in old.namelist():
            new.writestr(name, old.read(name).replace('é'.encode(), b'\xe9'))
    run(binary, 'dump', folder / 'latin2.epub', folder)
    check('a chapter in Latin-1', (folder / '0.flat').read_bytes()[3:].decode() == 'café\n')
    index = (folder / 'index').read_bytes()
    (folder / 'index').write_bytes(index[:-10])
    out = run(binary, 'dump', folder / 'latin2.epub', folder)[1]
    check('an index that was cut off is made again', len((folder / 'index').read_bytes()) == len(index) and 'chapter 0 1' in out, out)


def test_like_published(binary, folder):
    """What real books bring along: fonts, pictures, one huge chapter, other scripts."""
    rng = random.Random(3)
    junk = [(f'OEBPS/fonts/{i}.ttf', rng.randbytes(200000)) for i in range(4)] + [(f'OEBPS/images/{i}.jpg', rng.randbytes(90000)) for i in range(40)]
    # Shops scramble embedded fonts with this file; such a book is still readable.
    junk.append(('META-INF/encryption.xml', '<encryption><EncryptedData><CipherReference URI="OEBPS/fonts/0.ttf"/></EncryptedData></encryption>'))
    huge = ''.join(f'<p id="p{i}">{sentence(rng, 90)}</p>' for i in range(4000))
    scripts = '<p>Привет, мир</p><p>Καλημέρα κόσμε</p><p>שלום עולם</p><p>吾輩は猫である。名前はまだ無い。</p><p>𠮷野家</p>'
    make_book(folder / 'real.epub', ['<p><img src="../images/0.jpg" alt="Cover"/></p>', huge, scripts], extra=junk,
              title='Ὀδύσσεια ' + '長い題名' * 20, contents=[('Старт', 'text/c%200.xhtml', 1), ('End', 'text/c%201.xhtml#p3999', 1)])
    began = time.monotonic()
    code, out = run(binary, 'dump', folder / 'real.epub', folder)
    took = time.monotonic() - began
    check(f'fonts, pictures and a {len(huge) // 1024} KB chapter ({took:.1f} s here)', not code and out.count(' 1\n') >= 3 and 'contents 0 0 0 Старт' in out, out)
    check('a long title is cut between characters', '\ufffd' not in out and len(out.splitlines()[0].encode()) > 90, out)
    check('the huge chapter is whole', flat_words((folder / '1.flat').read_bytes()) == re.sub('<[^>]+>', ' ', huge).split())
    check('other scripts', flat_words((folder / '2.flat').read_bytes()) == re.sub('<[^>]+>', ' ', scripts).split())
    code, out = run(binary, 'pages', folder / '1.flat', 128, 160, 1, folder / 'text')
    check('the huge chapter pages both ways: ' + out.strip(), not code, out)


def test_plain_text(binary, folder):
    def looks(what, data, wanted, name='a.txt', options=()):
        (folder / name).write_bytes(data)
        code, out = run(binary, 'text', folder / name, folder / 'a.flat', *options)
        got = [p[2] for p in paragraphs((folder / 'a.flat').read_bytes())]
        check('plain text: ' + what, not code and got == wanted, (out, got))
    def wrap(text, width=70, first='', rest='', codec='utf-8'):
        return '\n'.join(textwrap.wrap(text, width, initial_indent=first, subsequent_indent=rest)).encode(codec)
    def kept(what, text, **more):
        looks(what + ' keeps its lines', text.encode(), [' '.join(l.split()) for l in text.split('\n') if l.strip()], **more)
    rng = random.Random(5)
    prose = [' '.join(rng.choice('a in the lamp harbor wind Ines evening under'.split()) for _ in range(90)) + '.' for _ in range(6)]
    looks('lines wrapped at a margin are joined', b'\xef\xbb\xbf' + b'\r\n\r\n\r\n'.join(wrap(p).replace(b'\n', b'\r\n') for p in prose), prose)
    looks('paragraphs that only an indent tells apart', b'\n'.join(wrap(p, first='    ') for p in prose), prose)
    looks('a wrapped text all indented', b'\n\n'.join(wrap(p, first='   ', rest='   ') for p in prose), prose)
    looks('an old Mac file', b'\r\r'.join(wrap(p).replace(b'\n', b'\r') for p in prose), prose)
    russian = [' '.join(rng.choice('город утром вдоль реки мосту Он вышел на улицу и ещё спал где'.split()) for _ in range(90)) for i in range(6)]
    looks('wrapped Russian in UTF-8', b'\n\n'.join(wrap(p) for p in russian), russian)
    looks('wrapped Russian in the codepage of the player', b'\n'.join(wrap(p, first='     ', codec='cp1251') for p in russian), russian, options=(0, 0, 3))
    looks('the codepage of the player past an English start', b'\n\n'.join([wrap(p) for p in prose] * 9 + [wrap(russian[0], codec='cp1251')]), prose * 9 + russian[:1], options=(0, 0, 3))
    looks('UTF-8 whatever the codepage of the player', b'\n\n'.join(wrap(p) for p in russian), russian, options=(0, 0, 10))
    chinese = '他清早出门的时候城里的人还在睡觉他沿着河边走到那座旧桥那里已经有两个人在等他了'
    looks('wrapped Chinese is joined without spaces', '\n\n'.join([chinese[:20] + '\n' + chinese[20:]] * 3).encode(), [chinese] * 3)
    kept('a poem', """The Lamp

The lamp was lit, the door was wide,
The snow lay blue along the hill,
And no one came from any side,
And all the house was standing still.""")
    kept('a poem in long lines', '\n'.join('And ' + ' '.join(rng.choice(WORDS) for _ in range(9)) for i in range(40)))
    for text in ("""# Setup

Install the tool, then run it:

```
make clean
make -j4
```

    int main(void)
    {
        return 0;
    }

Title two
=========

* one
* two
  - nested
1. first
10. tenth
100. hundredth

Name:   Bob
Phone:  1234
> quoted line one
> quoted line two
a) letter item
Apple     1.20   red
Pear      0.90   green
""", """Глава первая

— Ты пришёл? — спросил он.
— Пришёл.
– Is it you?
“Yes,” she said.
• a bullet
"""):
        kept('structure', text)
        # And within a wrapped text, where the margin is known.
        around = b'\n\n'.join(wrap(p) for p in prose)
        lines = [' '.join(l.split()) for l in text.split('\n') if l.strip()]
        looks('structure in a wrapped text', around + b'\n\n' + text.encode() + b'\n' + around, prose + lines + prose)
    long = 'word ' * 13 + 'words'
    for start in ('- ', '— ', '“', '" ', '• ', '12. ', '100) ', '> ', '    ', 'Name: ', '#', '|'):
        looks(f'a full line, then {start!r}', b'\n\n'.join(wrap(p) for p in prose) + f'\n\n{long}\n{start}x'.encode(), prose + [long, f'{start}x'.strip()])
    looks('long lines are paragraphs', b'a' * 150 + b'\nb\n\nc', ['a' * 150, 'b', 'c'])
    looks('Windows-1252', b'\x93caf\xe9\x94', ['“café”'])
    looks('Windows-1252 that begins as plain ASCII', b'word ' * 600 + b'\n\ncaf\xe9', [' '.join(['word'] * 600), 'café'])
    looks('bytes that are no characters', b'\xc0\x80 \xed\xa0\x80 \xf5 \xe2\x82', ['À€ í\xa0€ õ â‚'])
    text = 'Zürich “naïve” ' * 2000
    (folder / 'a.txt').write_bytes(('x' + text).encode())
    run(binary, 'text', folder / 'a.txt', folder / 'a.flat')
    check('plain text: characters across two reads', flat_words((folder / 'a.flat').read_bytes()) == ('x' + text).split())
    looks('an empty file', b'', [])
    looks('list items, headings and tables when joining is asked for', b'# Top\n\none\ntwo\n- a\n- b\nc\n12. d\n1984 e\n-f\n| g |\n| h |\n',
          ['# Top', 'one two', '- a', '- b c', '12. d 1984 e -f', '| g |', '| h |'], options=(0, 1))
    long_lines = b'a' * 150 + b'\nb\n'
    looks('a log is no wrapped text', b'10:01 a\n10:02 b\n\n10:03 c\nx\ty\n', ['10:01 a', '10:02 b', '10:03 c', 'x y'])
    looks('joined because asked', long_lines, ['a' * 150 + ' b'], options=(0, 1))
    looks('as it is: tabs and empty lines', b'a\tb\r\n\r\n  c\n1234567\td\n', ['a       b\x0b\x0b  c\x0b1234567 d\x0b'], options=(0, 2))
    looks('a drawing', b'\xc9\xcd\xbb\n\xdb\xb2\xb1\xb0\n', ['╔═╗\x0b█▓▒░\x0b'], 'a.nfo')
    looks('a drawing in UTF-8', '╔═╗\n'.encode(), ['╔═╗\x0b'], 'b.NFO')
    for number, codec, sample in ((1, 'cp437', 'Zürich ░▒▓ ½'), (2, 'cp1252', 'café “x”'), (3, 'cp1250', 'Příliš žluťoučký'), (5, 'cp1251', 'Привет мир'),
                                  (6, 'iso8859-7', 'Καλημέρα'), (11, 'cp932', '吾輩は猫 ｶﾅ である。'), (12, 'gbk', '山水火木'), (13, 'cp950', '山水火木'), (14, 'cp949', '안녕 세계')):
        for shift in range(3):      # puts the reads' borders within characters
            words = ['x' * shift + 'y'] + sample.split() * 700
            (folder / 'a.txt').write_bytes(' '.join(words).encode(codec))
            code, out = run(binary, 'text', folder / 'a.txt', folder / 'a.flat', number, 0)
            got = flat_words((folder / 'a.flat').read_bytes())
            check(f'plain text: {codec}, {shift}', not code and got == words, (out, got[:12]))
    looks('half a character at the end', '山'.encode('cp932') + b'\x8e', ['山?'], options=(11, 0))
    for line in (7, 90, 300, 9000):
        # Neither lines nor empty lines may come or go where a paragraph is split.
        lines = [('' if i % 5 == 3 else f'{i} ' + 'z' * line) for i in range(60000 // line)]
        (folder / 'a.txt').write_text('\n'.join(lines) + '\nend')
        run(binary, 'text', folder / 'a.txt', folder / 'a.flat', 0, 2)
        got = ['']
        for paragraph in (folder / 'a.flat').read_text().split('\n')[:-1]:
            shown = paragraph[3:].removesuffix('\x0b').split('\x0b')
            cut = ord(paragraph[1]) & 32
            got[-1] += shown.pop(0) if cut or got == [''] else ''
            got += shown
        check(f'as it is: lines of {line} stay whole', got == lines + ['end'], (got[:9], len(got), len(lines)))


def test_any_bytes(binary, folder, count):
    rng = random.Random(9)
    bad = []
    for i in range(count):
        data = b''.join(rng.choice([rng.randbytes(rng.randrange(60)), b'\n', b'\t', b' ', b'- ', b'12. ', b'\x81', b'word ' * 9]) for _ in range(rng.randrange(400)))
        # A soft hyphen alone between spaces is a word without width, which the margin check can't allow for.
        # (Of the other invisible characters no encoding here makes one of these bytes.)
        data = data.replace(b'\xad', b'x')
        (folder / 'any.txt').write_bytes(data)
        done = [run(binary, 'text', folder / 'any.txt', folder / 'any.flat', i % 15, i % 3)]
        done.append(run(binary, 'words', folder / 'any.flat'))
        if data.strip(bytes(range(33))):
            done.append(run(binary, 'pages', folder / 'any.flat', rng.choice([40, 128, 240]), 160, i % 2, folder / 'text'))
        bad += [(i, d) for d in done if d[0]]
    check('files of any bytes, in every encoding and layout', not bad, bad[:2])


def test_words(binary, folder):
    text = 'One two, three. Four “five!” Six-seven\n\nEight nine ten eleven.\n\n山水火木金。土日 ' + 'w' * 30
    (folder / 'a.txt').write_text(text)
    run(binary, 'text', folder / 'a.txt', folder / 'a.flat')
    code, out = run(binary, 'words', folder / 'a.flat')
    words, _, back = out.partition('--\n')
    check('words and their pauses', words.split('\n')[:-1] == ['One 0', 'two, 1', 'three. 2', 'Four 0', '“five!” 2', 'Six-seven 0', 'Eight 0', 'nine 0', 'ten 0',
          'eleven. 2', '山水火木 0', '金。 2', '土日 0', 'w' * 24 + ' 0', 'w' * 6 + ' 0'], out)
    (folder / 'b.txt').write_text('他清早出门的时候' * 200)
    run(binary, 'text', folder / 'b.txt', folder / 'b.flat')
    _, chinese = run(binary, 'words', folder / 'b.flat')
    steps = chinese.partition('--\n')[2].split()
    (folder / 'b.txt').write_text('a\ufeff\u2014 \ufeffb c\u200bd e\u200df \u2060 g')
    run(binary, 'text', folder / 'b.txt', folder / 'b.flat')
    _, plain = run(binary, 'words', folder / 'b.flat')
    check('words without what is invisible', [w.split()[0] for w in plain.partition('--')[0].splitlines()] == ['a\u2014', 'b', 'c', 'd', 'e\u200df', 'g'], plain)
    check('back in a text without spaces', 8 < len(steps) < 40, (len(steps), chinese[-200:]))
    (folder / 'b.txt').write_text('שָׁלוֹם cafe\u0301s ' + 'e\u0301' * 24 + 'x')
    run(binary, 'text', folder / 'b.txt', folder / 'b.flat')
    _, marked = run(binary, 'words', folder / 'b.flat')
    check('marks are no letters', [w.split()[0] for w in marked.partition('--')[0].splitlines()] == ['שָׁלוֹם', 'cafe\u0301s', 'e\u0301' * 24, 'x'], marked)
    check('back by sentences', not code and back.split()[-3:] == ['Eight', 'Four', 'One'], (code, out))
    rng = random.Random(8)
    many = [rng.choice(WORDS) for _ in range(20000)]
    (folder / 'a.txt').write_text(' '.join(many))
    run(binary, 'text', folder / 'a.txt', folder / 'a.flat')
    code, out = run(binary, 'words', folder / 'a.flat')
    check('every word of a long text, once', not code and [l.rsplit(' ', 1)[0] for l in out.split('--\n')[0].splitlines()] == many, out[-300:])


def page_case(binary, folder, name, body, width, height, justify):
    case = folder / f'{name}-{width}-{justify}'
    case.mkdir()
    flat = one_chapter(binary, case, body)
    code, out = run(binary, 'pages', case / '0.flat', width, height, justify, case / 'text')
    if code:
        return f'{name} {width}x{height}: {out}'
    shown = ''.join((case / 'text').read_text().split())
    wanted = LEFT_OUT.sub('', ''.join(flat_words(flat)))
    return None if shown == wanted else f'{name} {width}x{height}: text differs'


def test_pages(binary, folder, pool):
    rng = random.Random(2)
    mixed = ''.join(rng.choice([
        lambda: f'<h2>{sentence(rng, 5)}</h2>', lambda: f'<p>{sentence(rng, 80)} <i>{sentence(rng, 9)}</i> <b>{sentence(rng, 9)}</b> x</p>',
        lambda: f'<ul><li>{sentence(rng, 12)}</li><li>{sentence(rng, 3)}</li></ul>', lambda: '<hr/>', lambda: f'<p>a<br/><br/>{sentence(rng, 4)}<br/></p>',
        lambda: f'<blockquote><p>{sentence(rng, 30)}</p></blockquote>'])() for _ in range(120))
    bodies = {'mixed': mixed, 'chinese': '<p>' + ''.join(rng.choice('山水火木金土日月、。人') for _ in range(6000)) + '</p>',
              'two scripts': '<p>' + ''.join(rng.choice('山水火木ab  。') for _ in range(6000)) + '</p>',
              'one word': '<p>' + 'x' * 9000 + '</p>', 'soft hyphens': '<p>' + 'extra\u00adordi\u00adnary ' * 300 + '</p>',
              'invisible': '<p>' + ''.join(rng.choice(['word', 'a', ' b', ' c', ' d', '-', '\u2014', '山', '。'] + [x + 'e' for x in '\u200b\u200c\u200d\u2060\ufeff\ufe0e']) for _ in range(6000)) + '</p>',
              'long paragraph': f'<p>{sentence(rng, 4000)}</p>', 'long code': '<pre>' + ('x  y-z' * 60 + '\n') * 40 + '</pre>', 'code': '<pre>' + ''.join(f'  line {i}\n\n' for i in range(300)) + '</pre>', 'empty': ''}
    jobs = [pool.submit(page_case, binary, folder, n, b, w, h, j) for n, b in bodies.items()
            for w, h in ((128, 160), (240, 320), (320, 240), (40, 30)) for j in (0, 1)]
    moves = [pool.submit(place_case, binary, folder, n, b) for n, b in bodies.items() if b]
    bad = [j.result() for j in jobs if j.result()]
    check(f'{len(jobs)} chapters page the same forward and backward, no text lost', not bad, bad[:4])
    bad = [m.result() for m in moves if m.result()]
    check('a place stays on the page when the font or the layout changes', not bad, bad[:4])


def lines_of(binary, folder, text, width):
    folder.mkdir()
    one_chapter(binary, folder, f'<p>{text}</p>')
    code, out = run(binary, 'pages', folder / '0.flat', width, 160, 0, folder / 'text')
    return [' '.join(line.split()) for line in (folder / 'text').read_text().splitlines()] if not code else out


def test_line_ends(binary, folder):
    """A letter of these is 6 wide, a dash as well, a Chinese one 12."""
    for i, (what, text, width, wanted) in enumerate((
            ('after a dash', 'aaaa\u2014bbbb', 42, ['aaaa\u2014', 'bbbb']),
            ('a dash joined to the next word', 'aa bb\u2014\u2060cccc', 48, ['aa', 'bb\u2014cccc']),
            ('also from outside a style', 'aa bb\u2014<i>\ufeffcccc</i>', 48, ['aa', 'bb\u2014 cccc']),
            ('a dash joined to the word before', 'aaaa\ufeff\u2014bbbb', 42, ['aaaa\u2014', 'bbbb']),
            ('a joined space', 'aa bb \ufeffcccc', 48, ['aa', 'bb cccc']),
            ('a place without width', 'aaaa\u200bbbbb', 42, ['aaaa', 'bbbb']),
            ('which takes no room itself', 'aaaa\u200bbbbb', 48, ['aaaabbbb']),
            ('Chinese', '山山山', 24, ['山山', '山']),
            ('Chinese, joined', '山山\u2060山', 24, ['山', '山山']))):
        got = lines_of(binary, folder / f'ends {i}', text, width)
        check(f'where lines end: {what}', got == wanted, got)
    got = lines_of(binary, folder / 'joiners', '\u0647\u200d \u0646\u200c\u0647', 200)
    check('joiners stay in the text for the core to join by', got == ['\u0647\u200d \u0646\u200c\u0647'], got)


def place_case(binary, folder, name, body):
    own = folder / f'place {name}'
    own.mkdir()
    one_chapter(binary, own, body)
    code, out = run(binary, 'places', own / '0.flat')
    return (name, out) if code else None


# ---- Real books and texts, where there are any ----

class Letters(html.parser.HTMLParser):
    """The text of a chapter, by a parser that isn't the Reader's."""
    HIDDEN = 'head', 'script', 'style', 'title'

    def __init__(self, markup):
        super().__init__()
        self.text, self.hidden = [], 0
        self.feed(markup)

    def handle_starttag(self, tag, attributes):
        self.hidden += tag in self.HIDDEN

    def handle_endtag(self, tag):
        self.hidden -= tag in self.HIDDEN and self.hidden > 0

    def handle_data(self, data):
        if not self.hidden:
            self.text.append(data)


def letters(text):
    return re.sub(r'\W', '', text)


def chapters_of(book):
    package = ElementTree.fromstring(book.read('META-INF/container.xml')).find('.//{*}rootfile').get('full-path')
    root = ElementTree.fromstring(book.read(package))
    links = {i.get('id'): i.get('href') for i in root.findall('.//{*}manifest/{*}item')}
    return [posixpath.normpath(posixpath.join(posixpath.dirname(package), urllib.parse.unquote(links[i.get('idref')])))
            for i in root.findall('.//{*}spine/{*}itemref')]


def try_chapter(binary, flat, markup):
    """What is wrong with the chapter, or None"""
    shown = flat.with_suffix('.shown')
    for command in (('pages', flat, 128, 160, 0, shown), ('places', flat)):
        code, out = run(binary, *command)
        if code:
            return out.strip()
    # The Reader adds the numbers of lists and the descriptions of pictures.
    rest = iter(letters(shown.read_text(errors='replace')))
    return None if all(c in rest for c in letters(''.join(Letters(markup).text))) else 'text lost'


def test_real_books(binary, folder, books):
    for number, path in enumerate(sorted(books.glob('*.epub'))):
        place = folder / f'real{number}'
        place.mkdir()
        code, out = run(binary, 'dump', path, place)
        bad = [out[-200:]] if code else []
        with zipfile.ZipFile(path) as book:
            names = chapters_of(book)
            for i, name in enumerate(names):
                flat = place / f'{i}.flat'
                problem = try_chapter(binary, flat, book.read(name).decode('utf-8', 'replace')) if flat.exists() else 'missing'
                bad += [(name, problem)] if problem else []
        check(f'{path.name}: {len(names)} chapters', not bad, bad[:3])


def test_real_texts(binary, folder, texts):
    for path in sorted(p for p in texts.iterdir() if p.suffix in ('.txt', '.md', '.nfo')):
        flat, problems = folder / 'real.flat', []
        for lines in range(3):
            for command in (('text', path, flat, 0, lines), ('pages', flat, 128, 160, 0, folder / 'text'), ('places', flat), ('words', flat)):
                code, out = run(binary, *command)
                problems += [(lines, command[0], out[-200:])] if code else []
        check(path.name, not problems, problems[:2])


def damage(rng, data):
    data = bytearray(data)
    for _ in range(rng.choice([1, 3, 30])):
        at = rng.randrange(len(data))
        data[at] = rng.randrange(256)
    return bytes(data[:rng.randrange(len(data))] if rng.random() < .2 else data)


def fuzz(binary, folder, seed, seconds):
    rng = random.Random(seed)
    folder.mkdir()
    end, count = time.monotonic() + seconds, 0
    body = '<h1 id="a">T</h1>' + ''.join(f'<p>{sentence(rng, 30)}</p>' for _ in range(30))
    while time.monotonic() < end:
        # Stored books let the damage reach the XML; packed ones hit inflate.
        make_book(folder / 'good.epub', [body, body], method=rng.choice([zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED]), version=rng.choice([2, 3]))
        good = (folder / 'good.epub').read_bytes()
        for _ in range(20):
            (folder / 'bad.epub').write_bytes(damage(rng, good))
            (folder / 'index').unlink(missing_ok=True)
            code, out = run(binary, 'survive', folder / 'bad.epub', folder)
            count += 1
            if code:
                keep = Path(tempfile.gettempdir()) / f'reader-fuzz-{seed}.epub'
                keep.write_bytes((folder / 'bad.epub').read_bytes())
                return count, f'{keep}: {out}'
    return count, None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--quick', action='store_true', help='for every landing: some seconds in all')
    parser.add_argument('--seconds', type=float, default=10, help='how long to try damaged books')
    parser.add_argument('--books', type=Path, help='a folder with real .epub files')
    parser.add_argument('--texts', type=Path, help='a folder with real text files')
    options = parser.parse_args()
    seconds = 2 if options.quick else options.seconds
    any_bytes = 30 if options.quick else 200 if seconds < 60 else 1500
    with tempfile.TemporaryDirectory() as name, concurrent.futures.ThreadPoolExecutor(4) as pool:
        folder = Path(name)
        binary = build(folder)
        # The damaged books are tried while the other tests run.
        fuzzers = concurrent.futures.ThreadPoolExecutor(4)
        runs = [fuzzers.submit(fuzz, binary, folder / f'fuzz{i}', i, seconds) for i in range(4)]
        test_books(binary, folder)
        test_markup(binary, folder)
        test_links(binary, folder)
        test_pictures(binary, folder)
        test_unpacking_pictures(binary, folder)
        test_fonts(folder)
        test_stand_ins(binary, folder)
        test_font_names(binary, folder)
        test_results(binary, folder)
        test_limits(binary, folder)
        test_plain_text(binary, folder)
        test_words(binary, folder)
        test_any_bytes(binary, folder, any_bytes)
        test_like_published(binary, folder)
        test_pages(binary, folder, pool)
        test_line_ends(binary, folder)
        if options.books:
            test_real_books(binary, folder, options.books)
        if options.texts:
            test_real_texts(binary, folder, options.texts)
        results = [r.result() for r in runs]
        check(f'{sum(r[0] for r in results)} damaged books, no memory error', not any(r[1] for r in results), [r[1] for r in results if r[1]][:1])
    print(f'{failures} failed' if failures else 'all passed')
    sys.exit(bool(failures))


if __name__ == '__main__':
    main()
