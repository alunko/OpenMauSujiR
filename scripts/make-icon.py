"""アイコン (MauSuji.ico、TaskTray.ico) を描いて作る。絵柄や色を変えるときに使う。普段のビルドでは使わない。
使い方: python -X utf8 scripts/make-icon.py    (Pillow と Microsoft Edge が必要)
16〜24ピクセルは、線がつぶれないように専用の絵にしている。"""
import base64, io, os, struct, subprocess, tempfile
from pathlib import Path
from PIL import Image

OUT = Path(__file__).resolve().parent.parent / 'MauSuji'
INK = '#3B4453'; INK_SMALL = '#333C4A'      # 輪郭
BODY = ('#FFFFFF', '#C9D0DA')               # マウス
ARROW = ('#FFC14D', '#F57C00'); FLAT = '#FF9F1C'  # 矢印 (小さいときは単色)
SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
TRAY = [16, 20, 24, 32, 40, 48, 64]


def grad(name, c):
    return f'<linearGradient id="{name}" x1="0" y1="0" x2="0.6" y2="1"><stop offset="0" stop-color="{c[0]}"/><stop offset="1" stop-color="{c[1]}"/></linearGradient>'

def line(d, w, c):
    return f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'

def head(p, c, w):
    return f'<polygon points="{p}" fill="{c}" stroke="{c}" stroke-width="{w}" stroke-linejoin="round"/>'

def draw(z):
    """32ピクセル以上"""
    s = z < 48; e = 18 if s else 9
    g = '<g transform="rotate(-28 128 140) translate(-8 0)">' + line('M128 48 C128 26 112 28 106 12', e + 3, INK)
    g += f'<path d="M128 48 C178 48 194 96 194 142 C194 204 170 240 128 240 C86 240 62 204 62 142 C62 96 78 48 128 48Z" fill="url(#m)" stroke="{INK}" stroke-width="{e}"/>'
    g += line('M66 120 C100 132 156 132 190 120', e - 2, INK) + line('M128 52 V126', e - 2, INK)
    if not s:
        g += f'<rect x="118" y="72" width="20" height="34" rx="10" fill="{INK}"/>'
    arc = 'M150 44 C222 36 252 100 208 148'; tri = '164,192 170,128 228,186'
    k, b, edge, c = (32, 22, 46, FLAT) if s else (26, 16, 42, 'url(#o)')
    g += '</g>' + line(arc, edge, INK) + head(tri, INK, 12 + b) + line(arc, k, c) + head(tri, c, 12)
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="29 14 242 242"><defs>{grad("m", BODY)}{grad("o", ARROW)}</defs>{g}</svg>'

def draw_small(z):
    """24ピクセル以下。矢じりの縦と横の辺を、ピクセルの境目に合わせる"""
    u = z / 16; w = 1.0 if z < 20 else 1.2
    x, y, n = round(8.5 * u), round(13.5 * u), round(5.5 * u)
    tri = f'{x},{y} {x},{y - n} {x + n},{y}'
    arc = f'M{9*u} {round(2.2*u) + .5} C{14.5*u} {2.3*u} {15.4*u} {6*u} {12.4*u} {9.6*u}'
    g = f'<g transform="rotate(-26 {6.8*u} {8.8*u})">' + line(f'M{6.4*u} {2.6*u} V{.9*u}', w + .3, INK_SMALL)
    g += f'<ellipse cx="{6.6*u}" cy="{8.9*u}" rx="{4.5*u}" ry="{6.2*u}" fill="url(#m)" stroke="{INK_SMALL}" stroke-width="{w}"/>'
    g += f'<path d="M{2.4*u} {7.2*u} H{10.8*u} M{6.6*u} {2.9*u} V{7.2*u}" stroke="{INK_SMALL}" stroke-width="{w*.85}" fill="none"/></g>'
    g += line(arc, 2.5 * u + 2, INK_SMALL) + f'<polygon points="{tri}" fill="{INK_SMALL}" stroke="{INK_SMALL}" stroke-width="2"/>'
    g += line(arc, 2.5 * u, FLAT) + f'<polygon points="{tri}" fill="{FLAT}"/>'
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {z} {z}"><defs>{grad("m", ("#FFFFFF", "#D3D9E2"))}</defs>{g}</svg>'

def render():
    edge = next(p for p in (Path(os.environ[v]) / 'Microsoft/Edge/Application/msedge.exe' for v in ('ProgramFiles(x86)', 'ProgramFiles')) if p.exists())
    html, x = '<body style="margin:0">', 0
    for z in SIZES:
        svg = draw_small(z) if z <= 24 else draw(z)
        html += f'<img style="position:absolute;left:{x}px;top:0;width:{z}px;height:{z}px" src="data:image/svg+xml;base64,{base64.b64encode(svg.encode()).decode()}">'
        x += z
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        d = Path(d); (d / 'p.html').write_text(html, encoding='utf-8')
        subprocess.run([str(edge), '--headless=new', '--disable-gpu', '--no-first-run', '--hide-scrollbars', '--force-device-scale-factor=1',
            f'--user-data-dir={d / "profile"}', '--default-background-color=00000000', f'--window-size={x + 20},300',
            f'--screenshot={d / "o.png"}', (d / 'p.html').as_uri()], check=True, capture_output=True, timeout=60)
        atlas = Image.open(d / 'o.png').convert('RGBA'); atlas.load()
    out, x = {}, 0
    for z in SIZES:
        out[z] = atlas.crop((x, 0, x + z, z)); x += z
    return out

def write_ico(path, images):
    """256はPNG、ほかは32ビットのBMPで入れる"""
    data = []
    for z, im in images:
        if z == 256:
            b = io.BytesIO(); im.save(b, 'PNG', optimize=True); data.append(b.getvalue()); continue
        im = im.transpose(Image.Transpose.FLIP_TOP_BOTTOM); alpha = im.getchannel('A').load(); mask = bytearray()
        for y in range(z):
            row = bytearray((z + 31) // 32 * 4)
            for c in range(z):
                if alpha[c, y] == 0: row[c // 8] |= 128 >> c % 8
            mask += row
        px = im.tobytes('raw', 'BGRA')
        data.append(struct.pack('<IiiHHIIiiII', 40, z, z * 2, 1, 32, 0, len(px) + len(mask), 0, 0, 0, 0) + px + mask)
    head_, pos = struct.pack('<HHH', 0, 1, len(data)), 6 + 16 * len(data)
    for (z, _), b in zip(images, data):
        head_ += struct.pack('<BBBBHHII', z % 256, z % 256, 0, 0, 1, 32, len(b), pos); pos += len(b)
    path.write_bytes(head_ + b''.join(data))

if __name__ == '__main__':
    icons = render()
    write_ico(OUT / 'MauSuji.ico', [(z, icons[z]) for z in SIZES])
    write_ico(OUT / 'TaskTray.ico', [(z, icons[z]) for z in TRAY])
    print('作成しました:', OUT / 'MauSuji.ico', OUT / 'TaskTray.ico')
