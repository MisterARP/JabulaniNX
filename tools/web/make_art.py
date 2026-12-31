"""Draws the installer page's pictures (web/img/*.svg). Everything here is our own drawing: nothing comes from the game,
its cover, FIFA's emblem or the ball's maker. Run it from anywhere: python tools/web/make_art.py"""
import math
import random
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / 'web' / 'img'
GREEN, GOLD, RED, BLUE, BLACK, WHITE = '#007a4d', '#ffb612', '#de3831', '#0b2a86', '#111', '#fff'


def svg(name, w, h, body, extra=''):
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / name).write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}"{extra}>{body}</svg>\n',
                            encoding='utf-8', newline='\n')


# ---- flags, 60 x 40 -------------------------------------------------------------------------------------------------
def bars(colours, upright=False, sizes=None):
    sizes = sizes or [1] * len(colours)
    unit, at, out = (60 if upright else 40) / sum(sizes), 0, ''
    for c, s in zip(colours, sizes):
        x = f'x="{at:g}" width="{s * unit:g}" height="40"' if upright else f'y="{at:g}" width="60" height="{s * unit:g}"'
        out += f'<rect {x} fill="{c}"/>'
        at += s * unit
    return out


def star(x, y, r, c):
    p = ' '.join(f'{x + q * math.sin(a):.1f},{y - q * math.cos(a):.1f}'
                 for i in range(10) for a, q in [(i * math.pi / 5, r if i % 2 == 0 else r * .4)])
    return f'<polygon points="{p}" fill="{c}"/>'


def dot(x, y, r, c):
    return f'<circle cx="{x}" cy="{y}" r="{r}" fill="{c}"/>'


def cross(bg, c, inner=None):
    out = f'<rect width="60" height="40" fill="{bg}"/><path d="M0 20H60M22 0V40" stroke="{c}" stroke-width="{10 if inner else 7}"/>'
    return out + (f'<path d="M0 20H60M22 0V40" stroke="{inner}" stroke-width="5"/>' if inner else '')


SOUTH_AFRICA = (
    f'<rect width="60" height="20" fill="{RED}"/><rect y="20" width="60" height="20" fill="{BLUE}"/>'
    f'<path d="M0 0 30 20 0 40M27 20H60" fill="none" stroke="{WHITE}" stroke-width="13.4"/>'
    f'<path d="M0 3.350 24.970 20 0 36.650z" fill="{BLACK}"/><path d="M0 3.350 24.970 20 0 36.650" fill="none" stroke="{GOLD}" stroke-width="5"/>'
    f'<path d="M0 0 30 20 0 40M27 20H60" fill="none" stroke="{GREEN}" stroke-width="8"/>')
FLAGS = {
    'za': SOUTH_AFRICA,
    'mx': bars(['#006847', '#fff', '#ce1126'], True) + dot(30, 20, 4, '#9b6b2f'),
    'uy': bars(['#fff', '#0038a8'] * 4 + ['#fff']) + '<rect width="22" height="22" fill="#fff"/>' + dot(11, 11, 6, '#fcd116'),
    'fr': bars(['#0055a4', '#fff', '#ef4135'], True),
    'ar': bars(['#74acdf', '#fff', '#74acdf']) + dot(30, 20, 4.5, '#f6b40e'),
    'ng': bars(['#008751', '#fff', '#008751'], True),
    'gr': bars(['#0d5eaf', '#fff'] * 4 + ['#0d5eaf']) + '<rect width="22" height="22" fill="#0d5eaf"/><path d="M0 11H22M11 0V22" stroke="#fff" stroke-width="4.4"/>',
    'en': '<rect width="60" height="40" fill="#fff"/><path d="M0 20H60M30 0V40" stroke="#ce1124" stroke-width="8"/>',
    'us': bars((['#b22234', '#fff'] * 7)[:13]) + '<rect width="26" height="21.5" fill="#3c3b6e"/>' + ''.join(
        dot(4 + 6 * i, 4 + 6.5 * j, 1.3, '#fff') for i in range(4) for j in range(3)),
    'si': bars(['#fff', '#005da4', '#ed1c24']) + '<path d="M10 7h9v8q-4.500 6-9 0z" fill="#005da4"/>',
    'dz': bars(['#006233', '#fff'], True) + '<path d="M36 13a9 9 0 1 0 0 14a7.500 7.500 0 1 1 0-14" fill="#d21034"/>' + star(35, 20, 4, '#d21034'),
    'de': bars(['#111', '#dd0000', '#ffce00']),
    'gh': bars(['#ce1126', '#fcd116', '#006b3f']) + star(30, 20, 6.5, '#111'),
    'rs': bars(['#c6363c', '#0c4076', '#fff']),
    'nl': bars(['#ae1c28', '#fff', '#21468b']),
    'dk': cross('#c60c30', '#fff'),
    'jp': '<rect width="60" height="40" fill="#fff"/>' + dot(30, 20, 11, '#bc002d'),
    'cm': bars(['#007a5e', '#ce1126', '#fcd116'], True) + star(30, 20, 6, '#fcd116'),
    'it': bars(['#009246', '#fff', '#ce2b37'], True),
    'py': bars(['#d52b1e', '#fff', '#0038a8']) + dot(30, 20, 3.5, '#5b8c3a'),
    'br': '<rect width="60" height="40" fill="#009b3a"/><path d="M30 4 55 20 30 36 5 20z" fill="#fedf00"/>' + dot(30, 20, 8, '#002776'),
    'ci': bars(['#f77f00', '#fff', '#009e60'], True),
    'pt': bars(['#006600', '#ff0000'], True, [2, 3]) + dot(24, 20, 7, '#ffcc00') + dot(24, 20, 3.5, '#fff'),
    'es': bars(['#aa151b', '#f1bf00', '#aa151b'], sizes=[1, 2, 1]),
    'ch': '<rect width="60" height="40" fill="#d52b1e"/><path d="M20 20H40M30 10V30" stroke="#fff" stroke-width="6"/>',
    'hn': bars(['#0073cf', '#fff', '#0073cf']) + ''.join(dot(x, y, 1.6, '#0073cf') for x, y in [(24, 17), (36, 17), (30, 20), (24, 23), (36, 23)]),
    'cl': bars(['#fff', '#d52b1e']) + '<rect width="20" height="20" fill="#0039a6"/>' + star(10, 10, 6, '#fff'),
    'sk': bars(['#fff', '#0b4ea2', '#ee1c25']) + '<path d="M10 9h16v13q-8 10-16 0z" fill="#ee1c25" stroke="#fff" stroke-width="1.500"/><path d="M18 11v14M14 15h8M13 19h10" stroke="#fff" stroke-width="2"/>',
    'au': '<rect width="60" height="40" fill="#00247d"/><path d="M0 0 28 19M28 0 0 19" stroke="#fff" stroke-width="4"/><path d="M14 0V19M0 9.500H28" stroke="#fff" stroke-width="6"/><path d="M14 0V19M0 9.500H28" stroke="#cf142b" stroke-width="3"/>' + star(14, 30, 5, '#fff') + star(45, 8, 3, '#fff') + star(45, 32, 3, '#fff') + star(37, 19, 3, '#fff') + star(52, 17, 3, '#fff'),
}


def cloth(code, x, y, w, turn=0, shade=True):
    """A waving flag on its pole: the flag's drawing cut to a rippled outline."""
    s = w / 60
    return (f'<g transform="translate({x:.0f} {y:.0f}) rotate({turn}) scale({s:.2f})"><path d="M-1-3V70" stroke="#3a2417" stroke-width="2"/>'
            f'<g clip-path="url(#wave)"><g transform="skewY(4)">{FLAGS[code]}</g>'
            + ('<path d="M0-6H60V52H0z" fill="url(#ripple)"/>' if shade else '') + '</g></g>')


DEFS = ('<clipPath id="wave"><path d="M0 1C12-6 20 7 34 3S52 0 60 5V43C50 38 44 41 34 43S12 36 0 41z"/></clipPath>'
        '<linearGradient id="ripple"><stop stop-opacity=".25"/><stop offset=".2" stop-color="#fff" stop-opacity=".25"/>'
        '<stop offset=".45" stop-opacity=".22"/><stop offset=".7" stop-color="#fff" stop-opacity=".2"/><stop offset="1" stop-opacity=".25"/></linearGradient>')


# ---- the stadium: evening light, two tiers full of people, flags, and the pitch ---------------------------------------
def stadium():
    rnd = random.Random(2010)
    w, h = 1600, 900

    def rim(x, base, drop):  # the stands sag towards the middle, as a bowl seen from inside
        return base + drop * (1 - ((x - 800) / 800) ** 2)
    tiers = [(200, 105, 330, 120), (345, 135, 480, 150)]  # top base, sag; bottom base, sag
    out = ('<defs>' + DEFS +
           '<linearGradient id="sky" x2="0" y2="1"><stop stop-color="#f7a823"/><stop offset=".45" stop-color="#ffd98a"/><stop offset="1" stop-color="#fff1cf"/></linearGradient>'
           '<radialGradient id="sun"><stop stop-color="#fff" stop-opacity=".95"/><stop offset=".25" stop-color="#fff3c4" stop-opacity=".7"/><stop offset="1" stop-color="#ffd36b" stop-opacity="0"/></radialGradient>'
           '<linearGradient id="grass" x2="0" y2="1"><stop stop-color="#5da432"/><stop offset="1" stop-color="#1f6a22"/></linearGradient>'
           '<linearGradient id="roof" x2="0" y2="1"><stop stop-color="#6b2a14"/><stop offset="1" stop-color="#b9552a"/></linearGradient>'
           '<linearGradient id="stand" x2="0" y2="1"><stop stop-color="#5a2210"/><stop offset="1" stop-color="#a3481f"/></linearGradient></defs>'
           f'<rect width="{w}" height="{h}" fill="url(#sky)"/><circle cx="800" cy="215" r="520" fill="url(#sun)"/>')
    # the walkway between the two tiers, in shadow
    edge = ' '.join(f'{x} {rim(x, 300, 118):.0f}' for x in range(0, 1601, 80))
    out += f'<path d="M{edge} 1600 520 0 520z" fill="#3a160a"/>'
    # the calabash roof: an outer shell and its ribs
    for side in (1, -1):
        ribs = ''.join(f'<path d="M{-20 + i * 62} {-30 + i * 4}Q{70 + i * 78} {60 + i * 6} {-20 + i * 66} {232 + i * 9 - i * i * .5:.0f}" stroke="#ffcf87" stroke-opacity=".45" stroke-width="5" fill="none"/>' for i in range(9))
        out += (f'<g transform="translate({0 if side == 1 else 1600} 0) scale({side} 1)"><path d="M0 0H560Q470 150 590 262Q270 236 0 214z" fill="url(#roof)"/>'
                f'<g clip-path="url(#shell)">{ribs}</g><path d="M560 0Q470 150 590 262" stroke="#ffe1ad" stroke-width="7" fill="none"/></g>')
    out = out.replace('</defs>', '<clipPath id="shell"><path d="M0 0H560Q470 150 590 262Q270 236 0 214z"/></clipPath></defs>')
    shirts = ['#ffb612'] * 5 + ['#e8891b', '#f5d565', '#fff3da', '#de3831', '#007a4d', '#c65a1d', '#0b2a86', '#6d2b12', '#f0f0f0']
    for top, sag, low, sag2 in tiers:
        t = [(x, rim(x, top, sag)) for x in range(0, 1601, 80)]
        b = [(x, rim(x, low, sag2)) for x in range(1600, -1, -80)]
        out += '<path d="M' + ' '.join(f'{x} {y:.0f}' for x, y in t + b) + 'z" fill="url(#stand)"/>'
        groups = {}
        rows = 9
        for r in range(rows):
            size = 7.5 + r * .55
            x = rnd.uniform(-8, 0)
            while x < 1604:
                a, z = rim(x, top, sag), rim(x, low, sag2)
                y = a + 10 + (z - a - 16) * r / (rows - 1) + rnd.uniform(-2, 2)
                groups.setdefault((rnd.choice(shirts), round(size)), []).append(f'M{x:.0f} {y:.0f}h.1')
                x += size * rnd.uniform(1.15, 1.9)
        for (c, s), d in groups.items():
            out += f'<path d="{"".join(d)}" stroke="{c}" stroke-width="{s}" stroke-linecap="round"/>'
        out += '<path d="M' + ' '.join(f'{x} {y:.0f}' for x, y in reversed(b)) + '" stroke="#f3e1d5" stroke-width="9" fill="none"/>'
    codes = [c for c in FLAGS if c != 'za']
    rnd.shuffle(codes)
    for i in range(24):
        x = 14 + i * 67 + rnd.uniform(-10, 10)
        if 640 < x < 900:
            continue
        lower = i % 2
        y = rim(x, tiers[lower][0] + 25, tiers[lower][1]) + rnd.uniform(-5, 45)
        out += cloth(codes[i % len(codes)], x, y, 58 + lower * 26, rnd.choice([-12, -6, 5, 10]))
    # pitch
    d = ' '.join(f'{x} {rim(x, 492, 150):.0f}' for x in range(0, 1601, 80))
    out += f'<path d="M{d} 1600 900 0 900z" fill="url(#grass)"/><clipPath id="turf"><path d="M{d} 1600 900 0 900z"/></clipPath><g clip-path="url(#turf)">'
    for i in range(-9, 10, 2):
        out += f'<path d="M{800 + i * 70} 560 {800 + i * 190} 900h190L{870 + i * 70} 560z" fill="#fff" fill-opacity=".07"/>'
    out += ('<g fill="none" stroke="#fff" stroke-opacity=".8" stroke-width="4"><ellipse cx="800" cy="900" rx="300" ry="90"/>'
            '<path d="M0 690H1600"/><path d="M560 690 530 738H1070L1040 690"/></g></g>'
            # the foot fades into the page's own green (.stage), where the page is taller than the picture
            '<linearGradient id="foot" x2="0" y2="1"><stop stop-color="#2f7a28" stop-opacity="0"/><stop offset="1" stop-color="#2f7a28"/></linearGradient>'
            '<rect y="740" width="1600" height="160" fill="url(#foot)"/>')
    svg('stadium.svg', w, h, out, ' preserveAspectRatio="xMidYMin slice"')


# ---- the ball: white, with winged black panels edged in gold ----------------------------------------------------------
def ball():
    rnd = random.Random(7)
    wing = 'M-18-92C4-70 6-44-6-18S-16 34 10 62C-24 58-62 38-72 2S-52-74-18-92z'
    weave = ''
    for i in range(110):
        x, y = rnd.uniform(-72, 6), rnd.uniform(-88, 60)
        weave += f'<path d="M{x:.0f} {y:.0f}l5-7" stroke="{rnd.choice([GREEN, RED, GOLD, BLUE, "#8a6a35", GREEN])}"/>'
    core = 'M-26-50C-8-32-14-8-24 4S-30 30-20 42C-44 34-58 12-54-10S-40-44-26-50z'
    zig = ' '.join(f'{x:.1f} {y:.1f}' for i in range(19) for x, y in [(12 + 9 * math.cos(i / 18 * math.pi) + (3 if i % 2 else 0), -80 + i * 8.1)])
    panel = (f'<path d="{wing}" fill="{GOLD}" stroke="{GOLD}" stroke-width="13" stroke-linejoin="round"/>'
             f'<path d="{wing}" fill="#17130f"/><g clip-path="url(#w)" stroke-width="2.200" opacity=".9">{weave}</g>'
             f'<path d="{core}" fill="#fff"/><path d="M{zig}" stroke="#17130f" stroke-width="8" fill="none" stroke-linejoin="round"/>'
             f'<path d="M{zig}" stroke="#fff" stroke-width="1.800" fill="none"/>')
    body = (f'<defs><clipPath id="w"><path d="{wing}"/></clipPath><clipPath id="c"><circle cx="150" cy="150" r="145"/></clipPath>'
            '<radialGradient id="b" cx=".36" cy=".28" r=".8"><stop stop-color="#fff"/><stop offset=".6" stop-color="#f1ece6"/><stop offset="1" stop-color="#a89a8d"/></radialGradient>'
            '<radialGradient id="s" cx=".36" cy=".28" r=".78"><stop stop-color="#fff" stop-opacity=".35"/><stop offset=".55" stop-color="#fff" stop-opacity="0"/><stop offset="1" stop-color="#2b1206" stop-opacity=".55"/></radialGradient></defs>'
            '<circle cx="150" cy="150" r="145" fill="url(#b)"/><g clip-path="url(#c)">'
            '<path d="M150 150 150 20M150 150 262 215M150 150 38 215" stroke="#d6cdc4" stroke-width="3"/>')
    for a in (0, 120, 240):
        body += f'<g transform="rotate({a} 150 150) translate(92 150) scale(1.050)">{panel}</g>'
    svg('ball.svg', 300, 300, body + '<circle cx="150" cy="150" r="145" fill="url(#s)"/></g>')


# ---- patterns and ribbons -------------------------------------------------------------------------------------------
def trim():
    """The beaded band used between sections: triangles and a zigzag, 48 x 28, it repeats sideways."""
    svg('trim.svg', 48, 28, '<rect width="48" height="28" fill="#17130f"/><path d="M0 3 6 11 12 3zM24 3 30 11 36 3z" fill="#de3831"/>'
        '<path d="M12 3 18 11 24 3zM36 3 42 11 48 3z" fill="#ffb612"/><path d="M-6 22 0 14 6 22 12 14 18 22 24 14 30 22 36 14 42 22 48 14 54 22" fill="none" stroke="#fff" stroke-width="2.200"/>'
        '<path d="M0 26.500H48" stroke="#007a4d" stroke-width="3"/>', ' width="48" height="28"')


def ribbon():
    """The flag as cloth, for the foot of the first screen."""
    def edge(y, amp=26, lag=0.):
        return [(x, y + amp * math.sin(x / 230 + lag) + amp * .45 * math.sin(x / 97 + 1 + lag)) for x in range(0, 1601, 40)]

    def strip(a, b, c):
        p = ' '.join(f'{x} {y:.0f}' for x, y in a + b[::-1])
        return f'<path d="M{p}z" fill="{c}"/>'
    y = [edge(40 + v) for v in (0, 78, 92, 152, 166, 300)]
    out = strip(y[0], y[1], RED) + strip(y[1], y[2], WHITE) + strip(y[2], y[3], GREEN) + strip(y[3], y[4], WHITE) + strip(y[4], y[5], BLUE)

    def at(x, v):
        return 40 + v + 26 * math.sin(x / 230) + 26 * .45 * math.sin(x / 97 + 1)
    out += (f'<path d="M0 0 360 {at(360, 92):.0f}V{at(360, 152):.0f}L0 340z" fill="{WHITE}"/><path d="M0 14 330 {at(330, 92):.0f} 420 {at(420, 92):.0f}V{at(420, 152):.0f}L330 {at(330, 152):.0f} 0 326z" fill="{GREEN}"/>'
            f'<path d="M0 60 258 {at(258, 122):.0f} 0 282z" fill="{GOLD}"/><path d="M0 80 226 {at(226, 122):.0f} 0 262z" fill="{BLACK}"/>')
    folds = ''.join(f'<path d="M{x} 0C{x + 60} 120 {x - 50} 220 {x + 40} 340h{w}C{x + w - 10} 220 {x + w + 70} 120 {x + w - 20} 0z" fill="{c}" opacity="{o}"/>'
                    for x, w, c, o in [(150, 90, '#000', .16), (270, 60, '#fff', .16), (470, 130, '#000', .15), (640, 70, '#fff', .18),
                                       (850, 120, '#000', .16), (1010, 60, '#fff', .16), (1190, 140, '#000', .14), (1370, 70, '#fff', .16), (1500, 70, '#000', .15)])
    top = ' '.join(f'{x} {v:.0f}' for x, v in y[0])
    svg('ribbon.svg', 1600, 340, f'<clipPath id="k"><path d="M{top} 1600 340 0 340z"/></clipPath><g clip-path="url(#k)">{out}{folds}</g>', ' preserveAspectRatio="none"')


def swoosh():
    """Cut-paper arcs in the tournament's colours, for the light section."""
    out = ''
    for i, (c, w) in enumerate([(GREEN, 58), ('#8cc63f', 26), (GOLD, 64), ('#f58220', 30), (RED, 46), ('#17130f', 22), ('#2e9fd8', 40), (BLUE, 60)]):
        r = 560 - i * 58
        out += f'<path d="M{620 - r} 640C{600 - r} {380 - i * 8} {760 - r} {120 + i * 34} 640 {20 + i * 52}L{632} {20 + i * 52 + w * .25:.0f}C{800 - r} {150 + i * 36} {640 - r + w} {390 - i * 8} {620 - r + w} 640z" fill="{c}"/>'
    svg('swoosh.svg', 640, 640, out)


def flag_files():
    svg('za.svg', 60, 40, SOUTH_AFRICA, ' width="60" height="40"')


if __name__ == '__main__':
    for draw in (stadium, ball, trim, ribbon, swoosh, flag_files):
        draw()
    for f in sorted(OUT.glob('*.svg')):
        print(f'{f.name}: {f.stat().st_size / 1024:.0f} KB')
