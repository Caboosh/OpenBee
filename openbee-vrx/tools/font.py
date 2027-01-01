"""OpenBee's own font. Every letter is a few pen strokes on a grid with the corners cut off, like a honeycomb cell,
so one set of shapes gives all the sizes. Run this to rebuild font.h; add a file name to also save a picture (needs pillow)."""
import os, sys

def glyphs(w, h, c):
    """Strokes for each letter: lists of points from (0, 0) to (w, h). A point marked 1 keeps its sharp corner."""
    m, x, q = h // 2, w // 2, max(c, h // 5)
    a = (h * 5 + 4) // 9                                # crossbar a little below the middle
    f = h * 2 // 3
    s = 1
    return {
        '0': [[(0,0),(w,0),(w,h),(0,h),'loop']],
        '1': [[(x-c,c,s),(x,0,s),(x,h,s)], [(x-c,h),(x+c,h)]],
        '2': [[(0,q),(0,0),(w,0),(w,m),(0,m),(0,h,s),(w,h)]],
        '3': [[(0,q),(0,0),(w,0),(w,m),(w-x,m)], [(w-x,m),(w,m),(w,h),(0,h),(0,h-q)]],
        '4': [[(0,0),(0,f,s),(w,f)], [(w,0),(w,h)]],
        '5': [[(w,0),(0,0,s),(0,m,s),(w,m),(w,h),(0,h),(0,h-q)]],
        '6': [[(w,q),(w,0),(0,0),(0,h),(w,h),(w,m),(0,m)]],
        '7': [[(0,0),(w,0,s),(w,h//4,s),(x,m+c//2,s),(x,h)]],
        '8': [[(0,0),(w,0),(w,m),(0,m),'loop'], [(0,m),(w,m),(w,h),(0,h),'loop']],
        '9': [[(w,m),(0,m),(0,0),(w,0),(w,h),(0,h),(0,h-q)]],
        'A': [[(0,h),(0,0),(w,0),(w,h)], [(0,a),(w,a)]],
        'B': [[(0,m),(0,0,s),(w,0),(w,m),(0,m)], [(0,m),(w,m),(w,h),(0,h,s),(0,m)]],
        'C': [[(w,q),(w,0),(0,0),(0,h),(w,h),(w,h-q)]],
        'D': [[(0,0),(w,0),(w,h),(0,h,s),(0,0)]],
        'E': [[(w,0),(0,0,s),(0,h,s),(w,h)], [(0,m),(w-c//2-1,m)]],
        'F': [[(w,0),(0,0,s),(0,h)], [(0,m),(w-c//2-1,m)]],
        'G': [[(w,q),(w,0),(0,0),(0,h),(w,h),(w,m,s),(x,m)]],
        'H': [[(0,0),(0,h)], [(w,0),(w,h)], [(0,m),(w,m)]],
        'I': [[(x-c,0),(x+c,0)], [(x,0),(x,h)], [(x-c,h),(x+c,h)]],
        'J': [[(w,0),(w,h),(0,h),(0,h-q)]],
        'K': [[(0,0),(0,h)], [(w,0),(w,m-x,s),(x,m,s),(0,m)], [(x,m),(w,m+x,s),(w,h)]],
        'L': [[(0,0),(0,h,s),(w,h)]],
        'M': [[(0,h),(0,0,s),(x,x,s),(w,0,s),(w,h)]],
        'N': [[(0,h),(0,0)], [(0,(h-w)//2),(w,(h+w)//2)], [(w,0),(w,h)]],
        'O': [[(0,0),(w,0),(w,h),(0,h),'loop']],
        'P': [[(0,h),(0,0,s),(w,0),(w,a),(0,a)]],
        'Q': [[(0,0),(w,0),(w,h),(0,h),'loop'], [(w-x,h-x),(w,h)]],
        'R': [[(0,h),(0,0,s),(w,0),(w,m),(0,m)], [(x-c//2,m),(w,m+w-x+c//2,s),(w,h)]],
        'S': [[(w,q),(w,0),(0,0),(0,m),(w,m),(w,h),(0,h),(0,h-q)]],
        'T': [[(0,0),(w,0)], [(x,0),(x,h)]],
        'U': [[(0,0),(0,h),(w,h),(w,0)]],
        'V': [[(0,0),(0,h-x,s),(x,h,s),(w,h-x,s),(w,0)]],
        'W': [[(0,0),(0,h,s),(x,h-x,s),(w,h,s),(w,0)]],
        'X': [[(0,0),(0,m-x,s),(w,m+x,s),(w,h)], [(w,0),(w,m-x,s),(0,m+x,s),(0,h)]],
        'Y': [[(0,0),(0,m-x,s),(x,m,s),(w,m-x,s),(w,0)], [(x,m),(x,h)]],
        'Z': [[(0,0),(w,0,s),(w,m-x,s),(0,m+x,s),(0,h,s),(w,h)]],
        ' ': [], '.': [[(x,h),(x,h)]], '-': [[(c//2,m),(w-c//2,m)]], ':': [[(x,h//3),(x,h//3)], [(x,h-h//4),(x,h-h//4)]],
        '/': [[(w,0),(w,m-x,s),(0,m+x,s),(0,h)]],
    }

def cut(points, c):
    """Replace each unmarked corner with a diagonal of c pixels."""
    loop = points[-1] == 'loop'
    p = points[:-1] if loop else points
    out = []
    for i, v in enumerate(p):
        if (not loop and i in (0, len(p) - 1)) or len(v) > 2:
            out.append(v[:2]); continue
        for o in (p[i - 1], p[(i + 1) % len(p)]):
            dx, dy = o[0] - v[0], o[1] - v[1]
            n = min(c, max(abs(dx), abs(dy)))
            out.append((v[0] + (dx > 0) * n - (dx < 0) * n, v[1] + (dy > 0) * n - (dy < 0) * n))
    return out + out[:1] if loop else out

def draw(strokes, w, h, pen, c):
    """Rows of pixels, lowest bit on the left. The pen is square, with its corners off once it is wide enough."""
    rows = [0] * h
    off = pen // 4 if pen > 4 else 0
    tip = [(i, j) for i in range(pen) for j in range(pen) if min(i, pen-1-i) + min(j, pen-1-j) >= off]
    for s in strokes:
        pts = cut(s, c)
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            n = max(abs(x1 - x0), abs(y1 - y0), 1)
            for k in range(n + 1):
                px, py = (2 * x0 * n + 2 * (x1 - x0) * k + n) // (2 * n), (2 * y0 * n + 2 * (y1 - y0) * k + n) // (2 * n)
                for i, j in tip:
                    if px + i < w and py + j < h: rows[py + j] |= 1 << px + i
    return rows

ALL = ' .:-/0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ'
# name, letters, width, height, pen, cut, C type
SIZES = [('small', ALL, 5, 7, 1, 1, 'uint8_t'), ('medium', ALL, 7, 11, 2, 2, 'uint8_t'),
         ('big', '0123456789ABEFLR', 16, 26, 4, 4, 'uint16_t')]
# Small letters that need a hand: one string per row
BY_HAND = {('small', 'K'): '#...# #..#. #.#.. ##... #.#.. #..#. #...#', ('small', 'N'): '#...# ##..# ##..# #.#.# #..## #..## #...#',
           ('small', '4'): '#..#. #..#. #..#. ##### ...#. ...#. ...#.', ('small', 'Q'): '.###. #...# #...# #...# #.#.# #..#. .##.#',
           ('small', 'R'): '####. #...# #...# ####. #.#.. #..#. #...#', ('small', 'Y'): '#...# #...# .#.#. ..#.. ..#.. ..#.. ..#..',
           ('small', '7'): '##### ....# ...#. ..#.. ..#.. ..#.. ..#..', ('small', 'X'): '#...# #...# .#.#. ..#.. .#.#. #...# #...#',
           ('medium', 'G'): '..####. .##..## ##..... ##..... ##..... ##.#### ##...## ##...## ##...## .##..## ..####.',
           ('medium', 'K'): '##...## ##...## ##..##. ##.##.. ####... ###.... ####... ##.##.. ##..##. ##...## ##...##',
           ('medium', 'M'): '##...## ###.### ####### ##.#.## ##.#.## ##...## ##...## ##...## ##...## ##...## ##...##',
           ('medium', 'N'): '##...## ##...## ###..## ###..## ####.## ##.#.## ##.#### ##..### ##..### ##...## ##...##',
           ('medium', 'Q'): '..###.. .##.##. ##...## ##...## ##...## ##...## ##...## ##.#.## ##.#### .##.##. ..##.##',
           ('medium', 'R'): '#####.. ##..##. ##...## ##...## ##..##. #####.. ####... ##.##.. ##..##. ##...## ##...##',
           ('medium', 'V'): '##...## ##...## ##...## ##...## ##...## ##...## ##...## .##.##. .##.##. ..###.. ...#...',
           ('medium', 'W'): '##...## ##...## ##...## ##...## ##...## ##...## ##.#.## ##.#.## ####### ###.### ##...##',
           ('medium', 'X'): '##...## ##...## .##.##. .##.##. ..###.. ..###.. ..###.. .##.##. .##.##. ##...## ##...##',
           ('medium', 'Y'): '##...## ##...## ##...## .##.##. .##.##. ..###.. ..###.. ..##... ..##... ..##... ..##...'}

def build():
    fonts = {}
    for name, letters, w, h, pen, c, _ in SIZES:
        shapes = glyphs(w - pen, h - pen, c)
        fonts[name] = {g: draw(shapes[g], w, h, pen, c) for g in letters}
        for (n, g), rows in BY_HAND.items():
            if n == name: fonts[name][g] = [sum(1 << i for i, x in enumerate(r) if x == '#') for r in rows.split()]
    return fonts

def header(fonts):
    out = ['/* Made by tools/font.py. Change the letters there, not here. One number per row of pixels, lowest bit on the left. */']
    for name, letters, w, h, _, _, t in SIZES:
        out.append('static const %s %s_rows[][%d] = {' % (t, name, h))
        out += ['    {%s},   /* %s */' % (','.join('0x%X' % r if r > 9 else str(r) for r in fonts[name][g]), g) for g in letters]
        out.append('};')
        out.append('static const struct font %s = { "%s", %s_rows, %d, %d, sizeof %s_rows[0][0] };' % (name, letters, name, w, h, name))
    return '\n'.join(out) + '\n'

if __name__ == '__main__':
    fonts = build()
    open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'font.h'), 'w', newline='\n').write(header(fonts))
    if len(sys.argv) > 1:
        from PIL import Image
        im = Image.new('L', (330, 130)); y = 3
        for name, letters, w, h, *_ in SIZES:
            x = 3
            for g in letters:
                if x + w > 328: x = 3; y += h + 2
                for j, r in enumerate(fonts[name][g]):
                    for i in range(w):
                        if r >> i & 1: im.putpixel((x + i, y + j), 255)
                x += w + 2
            y += h + 4
        im.resize((im.width * 4, im.height * 4), 0).save(sys.argv[1])
