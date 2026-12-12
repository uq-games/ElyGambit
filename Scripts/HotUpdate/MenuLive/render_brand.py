"""Render two transparent typographic title treatments. No character or scene is rasterized."""
from pathlib import Path
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
from resvg_py import svg_to_bytes

here = Path(__file__).resolve().parent
fonts = here.parents[2] / 'SourceArt/UI/Fonts20261106'


def word(value, font, x, y, size, spacing, fill):
    face = TTFont(fonts / font)
    glyphs = face.getGlyphSet()
    names = [face.getBestCmap()[ord(c)] for c in value]
    scale = size / face["head"].unitsPerEm
    x -= (sum(glyphs[n].width for n in names)*scale + (len(names)-1)*spacing)/2
    paths = []
    for n in names:
        pen = SVGPathPen(glyphs)
        glyphs[n].draw(pen)
        paths.append(f'<path fill="{fill}" transform="translate({x},{y}) scale({scale},-{scale})" d="{pen.getCommands()}"/>')
        x += glyphs[n].width*scale + spacing
    return ''.join(paths)


for edition in (2, 3):
    dark = edition == 2
    x, ink, glow = (442, '#061434', '#98ebff') if dark else (1478, '#441531', '#ffdacb')
    matrix = '' if dark else 'translate(1920 0) scale(-1 1)'
    elements = [f'''<svg xmlns="http://www.w3.org/2000/svg" width="1920" height="1080">
    <defs><linearGradient id="shade">
      <stop stop-color="{ink}" stop-opacity=".95"/>
      <stop offset=".36" stop-color="{ink}" stop-opacity=".78"/>
      <stop offset=".57" stop-color="{ink}" stop-opacity="0"/>
    </linearGradient>
    <linearGradient id="silver" x1="0" y1="0" x2=".15" y2="1">
      <stop stop-color="#fff"/><stop offset=".58" stop-color="#fff9f5"/><stop offset="1" stop-color="{glow}"/>
    </linearGradient></defs>
    <g transform="{matrix}"><rect width="1920" height="1080" fill="url(#shade)"/>''']
    for i in range(11):
        y = 882 + i*12
        curve = f'M-30 {y-i*15} C215 {y-18} 490 {y+170} 870 {y+2*i}' if dark else f'M-50 {y-10*i} Q230 {y+210} 796 {y+50}'
        elements.append(f'<path d="{curve}" stroke="{glow}" stroke-opacity="{.20-.014*i}" fill="none" stroke-width="1.6"/>')
    elements.append(f'</g><g transform="translate({x},241)" stroke="{glow}" fill="none">')
    for r in (74, 80):
        elements.append(f'<circle r="{r}" opacity=".52" stroke-width="1.2"/>')
    for i in range(8):
        elements.append(f'<path transform="rotate({45*i})" d="M0 -92 L4 -77 L0 -68 L-4 -77 Z" fill="{glow}"/>')
    if dark:
        elements.append(f'<path fill="{glow}" d="M-7 -57 A55 55 0 1 0 54 9 Q-18 42 -7 -57 Z"/>')
        elements.append(f'<path fill="#fff" d="M16 -51 Q18 -17 46 -16 Q18 -14 16 14 Q14 -14 -10 -16 Q14 -17 16 -51Z"/>')
    else:
        for i in range(6):
            elements.append(f'<path transform="rotate({i*60})" stroke-width="2" fill="{glow}" fill-opacity=".3" d="M0 0 Q-31 -32 0 -62 Q31 -32 0 0 L0 -45Z"/>')
        elements.append(f'<circle fill="#fff8d9" r="9"/>')
    for s in (-1, 1):
        elements.append(f'<path transform="scale({s} 1)" d="M100 0 H228 m-90 0 8 -4 8 4 -8 4Z M0 305 H241 l7 -5 7 5 -7 5 -7 -5" fill="{glow}" stroke-width="1.5"/>')
    elements.append(f'<path d="M0 295 L10 305 L0 315 L-10 305 Z" fill="{glow}"/>')
    elements.append('</g>')
    elements.append(word('往世之弈', 'NotoSerifCJKsc-Regular.otf' if dark else 'LXGWWenKai-Regular.ttf', x, 454, 120 if dark else 134, 13, 'url(#silver)'))
    elements.append(word('ELYGAMBIT', 'Cinzel-Regular.ttf', x, 507, 30, 12, '#fff8ed'))
    elements.append('</svg>')
    raw = svg_to_bytes(svg_string=''.join(elements), skip_system_fonts=True)
    (here / 'editions' / f'{edition}.png').write_bytes(raw)

# Windows supports a PNG stream for the 256 px entry of an ICO.
import struct
emblem = ''.join(elements)
emblem = emblem[emblem.index('<g transform="translate(1478,241)'):].split('</g>')[0]
svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="-110 -110 220 220" width="256" height="256"><circle r="108" fill="#331e42"/>{emblem.replace("translate(1478,241)", "translate(0,0)")}</g></svg>'
icon = svg_to_bytes(svg_string=svg, skip_system_fonts=True)
(here / 'flower.ico').write_bytes(struct.pack("<3H4B2H2I",0,1,1,0,0,0,0,1,32,len(icon),22) + icon)
