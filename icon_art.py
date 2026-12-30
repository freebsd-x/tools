#!/usr/bin/env python3
"""The apps' icons, each drawn here: python3 tools/icon_art.py, in the workspace's folder,
writes apps/<App>.xapp/Resources/icon.svg. One is (top colour, bottom colour, what's on it,
in a square of 100). Each shows a thing one knows the app by, still told at 20 pixels; only
shapes, strokes and plain gradients, which is what the desktop's SVG drawing has."""
import math, os, sys
def S(d, c, w, extra=''): return f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"{extra}/>'
def R(x, y, w, h, c, rx=0): return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{c}"/>'
def C(x, y, r, c): return f'<circle cx="{x}" cy="{y}" r="{r}" fill="{c}"/>'
def P(d, c): return f'<path d="{d}" fill="{c}"/>'
def L(x, y, w, c, h=4): return R(x, y, w, h, c, h / 2)
PENCIL = lambda x, y, k=1: (f'<g transform="translate({x} {y}) rotate(45) scale({k})">' + R(-6, -40, 12, 7, '#ff8a80', 3) + R(-6, -35, 12, 4, '#cfd8dc') +
                            R(-6, -31, 12, 27, '#ffb300') + R(-2, -31, 4, 27, '#ffca45') + P('M-6 -4 H6 L0 9 Z', '#ffe0b2') + P('M-2.4 3.8 H2.4 L0 9 Z', '#37474f') + '</g>')
gear = "M44.3 27.7 L44.8 19.4 L55.2 19.4 L55.7 27.7 L61.7 30.2 L67.9 24.7 L75.3 32.1 L69.8 38.3 L72.3 44.3 L80.6 44.8 L80.6 55.2 L72.3 55.7 L69.8 61.7 L75.3 67.9 L67.9 75.3 L61.7 69.8 L55.7 72.3 L55.2 80.6 L44.8 80.6 L44.3 72.3 L38.3 69.8 L32.1 75.3 L24.7 67.9 L30.2 61.7 L27.7 55.7 L19.4 55.2 L19.4 44.8 L27.7 44.3 L30.2 38.3 L24.7 32.1 L32.1 24.7 L38.3 30.2 Z"
def ring(cx, cy, r, w, a0, a1, c):
    a, b = math.radians(a0), math.radians(a1)
    return f'<path d="M{cx+r*math.cos(a):.2f} {cy+r*math.sin(a):.2f} A{r} {r} 0 0 1 {cx+r*math.cos(b):.2f} {cy+r*math.sin(b):.2f}" fill="none" stroke="{c}" stroke-width="{w}"/>'
A = {
 'AppManager': ('#7f8cf0', '#4450b8', R(21, 21, 26, 26, '#ffffff', 7) + R(53, 21, 26, 26, '#ffd54f', 7) + R(21, 53, 26, 26, '#80e5b0', 7) + S('M66 55 V77 M55 66 H77', '#ffffff', 8)),
 'Archive': ('#e9a94f', '#a9651d', R(22, 40, 56, 38, '#f3d9a8', 5) + R(17, 24, 66, 19, '#fff1d6', 5) + ''.join(R(45 if i % 2 else 50, 24 + i * 5, 5, 5, '#7a4a14') for i in range(6)) + R(43, 53, 14, 17, '#7a4a14', 4) + R(47.5, 60, 5, 6, '#fff1d6', 2)),
 'Assistant': ('#9a86f5', '#5a3fc8', P('M26 20 H74 A10 10 0 0 1 84 30 V58 A10 10 0 0 1 74 68 H50 L34 82 V68 H26 A10 10 0 0 1 16 58 V30 A10 10 0 0 1 26 20 Z', '#ffffff') + P('M48 26 L52.5 39.5 L66 44 L52.5 48.5 L48 62 L43.5 48.5 L30 44 L43.5 39.5 Z', '#6a4de0') + P('M69 27 L71 33 L77 35 L71 37 L69 43 L67 37 L61 35 L67 33 Z', '#f5a623')),
 'Browser': ('#48b0ff', '#1460d2', C(50, 50, 31, '#ffffff') + S('M50 19 V81 M19 50 H81', '#1f74e0', 4.5) + '<ellipse cx="50" cy="50" rx="14" ry="31" fill="none" stroke="#1f74e0" stroke-width="4.5"/>' + S('M24.5 34 H75.5 M24.5 66 H75.5', '#1f74e0', 4.5)),
 'Calculator': ('#41cf8a', '#0d8a53', R(25, 15, 50, 70, '#ffffff', 8) + R(31, 21, 38, 16, '#17483a', 4) + S('M59 26 V32', '#8df5c0', 3.5) + S('M64 26 V32', '#8df5c0', 3.5) + ''.join(R(31 + 13.5 * c, 43 + 13 * r, 11, 10, '#ff9f1c' if c == 2 else '#b8c4cc', 3) for r in range(3) for c in range(3))),
 'Calendar': ('#ff7a6b', '#cf3329', R(20, 23, 60, 58, '#ffffff', 8) + P('M20 41 V31 A8 8 0 0 1 28 23 H72 A8 8 0 0 1 80 31 V41 Z', '#8e1c16') + S('M35 17 V28 M65 17 V28', '#ffe3df', 6) + S('M34 50 H46 L40 57.5 A7.5 7.5 0 1 1 33 68', '#37474f', 5.5) + S('M56 54 L62 49.5 V74', '#37474f', 5.5)),
 'Camera': ('#9fadc2', '#4f5b70', P('M36 30 L41 21 H59 L64 30 Z', '#ffffff') + R(15, 29, 70, 47, '#ffffff', 9) + C(50, 52, 19, '#2a3342') + C(50, 52, 13, '#3f8cff') + C(50, 52, 7, '#173a86') + C(45, 47, 3.4, '#ffffff') + C(76, 38, 3.6, '#ff5252')),
 'Clock': ('#56678a', '#222d45', C(50, 50, 32, '#ffffff') + ''.join(S(f'M{50+27*math.sin(a):.1f} {50-27*math.cos(a):.1f} L{50+23*math.sin(a):.1f} {50-23*math.cos(a):.1f}', '#90a0b4', 4) for a in (0, math.pi / 2, math.pi, 3 * math.pi / 2)) + S('M50 50 V31', '#22304a', 6) + S('M50 50 L63 58', '#22304a', 6) + S('M50 50 L36 64', '#ff4d4d', 3) + C(50, 50, 4, '#ff4d4d')),
 'Code': ('#25b8a6', '#0a6a60', S('M33 31 L15 50 L33 69 M67 31 L85 50 L67 69', '#ffffff', 8.5) + S('M57 25 L43 75', '#ffd54f', 8.5)),
 'ColorPicker': ('#c77bf7', '#7a2cc4', P('M50 18 C30 18 15 32 15 50 C15 68 30 82 48 82 C55 82 57 77 55 72 C52 65 56 60 64 60 H72 C80 60 85 55 85 47 C85 30 69 18 50 18 Z', '#ffffff') + C(34, 40, 6.5, '#ff5252') + C(50, 31, 6.5, '#ffb300') + C(67, 40, 6.5, '#2fbf71') + C(30, 57, 6.5, '#2f86ff')),
 'Contacts': ('#38c6d6', '#0a7688', R(26, 16, 52, 68, '#ffffff', 8) + R(26, 16, 11, 68, '#0b5f6e', 5) + ''.join(R(20, y, 11, 7, '#ffd54f', 3) for y in (26, 46, 66)) + C(58, 41, 9.5, '#0b8fa3') + P('M42 70 A16 16 0 0 1 74 70 Z', '#0b8fa3')),
 'DemoApp': ('#5a9cff', '#2550c4', R(19, 21, 62, 24, '#ffffff', 12) + C(69, 33, 9, '#2fbf71') + S('M23 58 H77', '#a9c6ff', 7) + S('M23 58 H45', '#ffffff', 7) + C(47, 58, 8.5, '#ffd54f') + R(19, 72, 13, 13, '#ffffff', 3.5) + S('M22.5 78.5 L25 81 L29 75.5', '#2550c4', 2.6) + L(38, 75, 40, '#ffffff', 7)),
 'DiskManager': ('#8fa6c0', '#43566e', R(22, 14, 56, 72, '#eef3f8', 8) + C(50, 44, 23, '#9fb1c4') + C(50, 44, 18, '#c7d3df') + C(50, 44, 6, '#43566e') + S('M70 74 L55 50', '#27364a', 6) + C(70, 74, 6, '#27364a') + C(32, 76, 3.6, '#2fbf71')),
 'Files': ('#56b4ff', '#1b66d2', P('M16 32 A6 6 0 0 1 22 26 H40 L48 34 H78 A6 6 0 0 1 84 40 V52 H16 Z', '#e8a20c') + R(24, 38, 52, 26, '#ffffff', 3) + P('M16 46 H84 V72 A6 6 0 0 1 78 78 H22 A6 6 0 0 1 16 72 Z', '#ffcb3d')),
 'FontManager': ('#e08a5a', '#96451f', S('M16 74 L35 26 L54 74 M23 58 H47', '#ffffff', 8.5) + '<circle cx="70" cy="62" r="11" fill="none" stroke="#ffe08a" stroke-width="7.5"/>' + S('M82 49 V74', '#ffe08a', 7.5)),
 'GpuDemo': ('#62cf7c', '#1c7a3c', S('M36 14 V86 M50 14 V86 M64 14 V86 M14 36 H86 M14 50 H86 M14 64 H86', '#e4f8e9', 5) + R(24, 24, 52, 52, '#14301d', 7) + P('M50 33 L68 65 H32 Z', '#ffd54f') + P('M50 33 L50 65 H32 Z', '#ff7043')),
 'ImageViewer': ('#ffa06b', '#dd4f24', R(14, 22, 72, 56, '#ffffff', 7) + R(20, 28, 60, 44, '#8fd3ff', 3) + C(66, 40, 6.5, '#ffc928') + P('M20 72 V62 L38 42 L58 64 L58 72 Z', '#2e9e5b') + P('M44 72 L62 52 L80 70 V72 Z', '#54c47d')),
 'Installer': ('#7393e8', '#2e489a', R(14, 20, 72, 48, '#ffffff', 7) + R(20, 26, 60, 36, '#24365f', 3) + R(43, 68, 14, 9, '#cfd9ee') + L(32, 76, 36, '#ffffff', 6) + S('M50 31 V52 M41 45 L50 54 L59 45', '#6df2a5', 6.5)),
 'Mail': ('#4faeff', '#1560d4', R(14, 26, 72, 49, '#ffffff', 7) + S('M19 70 L41 51 M81 70 L59 51', '#a9cdf8', 4) + S('M18 31 L45 53 A8 8 0 0 0 55 53 L82 31', '#e53935', 6)),
 'Maps': ('#6bcf7c', '#24803c', P('M14 30 L38 22 V74 L14 82 Z', '#fff7df') + P('M38 22 L62 30 V82 L38 74 Z', '#cdeccb') + P('M62 30 L86 22 V74 L62 82 Z', '#fff7df') + S('M15 66 L38 56 L62 66 L85 54', '#5aa9ff', 5.5) + P('M58 14 A17 17 0 0 1 75 31 C75 45 58 61 58 61 C58 61 41 45 41 31 A17 17 0 0 1 58 14 Z', '#e53935') + C(58, 31, 6.5, '#ffffff')),
 'MusicPlayer': ('#ff70a6', '#a62bb8', P('M37 28 A4 4 0 0 1 40 24 L72 17 A4 4 0 0 1 77 21 V35 L37 44 Z', '#ffffff') + S('M40.5 32 V70 M73.5 26 V62', '#ffffff', 7) + '<ellipse cx="31" cy="71" rx="13" ry="10.5" fill="#ffffff"/><ellipse cx="64" cy="63" rx="13" ry="10.5" fill="#ffffff"/>'),
 'Notes': ('#ffd95a', '#ee9a0c', R(22, 20, 56, 62, '#fffdf2', 6) + P('M22 38 V26 A6 6 0 0 1 28 20 H72 A6 6 0 0 1 78 26 V38 Z', '#b36b00') + S('M34 14 V26 M50 14 V26 M66 14 V26', '#ffffff', 5) + L(31, 47, 38, '#c9a24a') + L(31, 58, 38, '#c9a24a') + L(31, 69, 24, '#c9a24a')),
 'PDFViewer': ('#ff6d62', '#ad1f1f', P('M30 13 H60 L78 31 V81 A6 6 0 0 1 72 87 H30 A6 6 0 0 1 24 81 V19 A6 6 0 0 1 30 13 Z', '#ffffff') + P('M60 13 L78 31 H64 A4 4 0 0 1 60 27 Z', '#ffc4bf') + R(14, 44, 72, 29, '#7d1212', 5) + S('M23 66 V51 H28 A4.5 4.5 0 0 1 28 60 H23 M43 51 V66 H46 A7.5 7.5 0 0 0 46 51 Z M66 66 V51 H76 M66 58.5 H74', '#ffffff', 4.2)),
 'Recovery': ('#2fbdb0', '#08605c', '<circle cx="50" cy="50" r="24" fill="none" stroke="#ffffff" stroke-width="17"/>' + ''.join(ring(50, 50, 24, 17, a - 22, a + 22, '#e53935') for a in (45, 135, 225, 315))),
 'Scene3D': ('#8d7df2', '#4531b8', P('M50 16 L80 33 L50 50 L20 33 Z', '#ffffff') + P('M20 33 L50 50 V85 L20 68 Z', '#b9adff') + P('M80 33 L50 50 V85 L80 68 Z', '#ffb84d')),
 'Settings': ('#a3aec0', '#505b6e', P(gear, '#ffffff') + C(50, 50, 13, '#4f7cf0') + C(50, 50, 6, '#ffffff')),
 'TaskManager': ('#36bfd0', '#0a5f70', R(14, 20, 72, 60, '#07313b', 8) + S('M20 40 H80 M20 60 H80', '#1c5562', 2.5) + S('M20 54 H33 L41 32 L53 70 L61 46 L65 54 H80', '#7dffb2', 6)),
 'Terminal': ('#4d5868', '#12161d', R(13, 19, 74, 62, '#0b0f14', 8) + P('M13 33 V27 A8 8 0 0 1 21 19 H79 A8 8 0 0 1 87 27 V33 Z', '#c8d1dc') + C(21, 26, 2.8, '#ff5f57') + C(30, 26, 2.8, '#febc2e') + C(39, 26, 2.8, '#28c840') + S('M25 45 L38 56 L25 67', '#5dffa0', 7) + S('M48 68 H68', '#ffffff', 7)),
 'TextEditor': ('#7491ff', '#344bc4', R(20, 15, 52, 70, '#ffffff', 7) + L(28, 26, 36, '#8a9be0', 5) + L(28, 38, 36, '#8a9be0', 5) + L(28, 50, 26, '#8a9be0', 5) + L(28, 62, 18, '#8a9be0', 5) + PENCIL(52, 76, 1.1)),
 'VideoPlayer': ('#ff6a8e', '#bd144c', R(12, 20, 76, 60, '#3a0a1b', 7) + ''.join(R(17 + 14.2 * i, y, 8, 7, '#ffffff', 2) for i in range(5) for y in (24, 69)) + P('M41 37.5 A2.5 2.5 0 0 1 45 35.5 L65 48 A2.5 2.5 0 0 1 65 52 L45 64.5 A2.5 2.5 0 0 1 41 62.5 Z', '#ffffff')),
 'Chat': ('#5fd08a', '#17935a', P('M22 26 H68 A8 8 0 0 1 76 34 V56 A8 8 0 0 1 68 64 H44 L30 76 V64 H22 A8 8 0 0 1 14 56 V34 A8 8 0 0 1 22 26 Z', '#ffffff') + P('M48 70 H70 A12 12 0 0 0 82 58 V44 A6 6 0 0 1 88 50 V72 A6 6 0 0 1 82 78 H76 V86 L66 78 H54 A6 6 0 0 1 48 72 Z', '#c9f2da') + C(32, 45, 4, '#17935a') + C(45, 45, 4, '#17935a') + C(58, 45, 4, '#17935a')),
 'Weather': ('#5cc0ff', '#1a72d0', ''.join(S(f'M{64+21*math.cos(a):.1f} {36+21*math.sin(a):.1f} L{64+26*math.cos(a):.1f} {36+26*math.sin(a):.1f}', '#ffd23f', 5) for a in [i * math.pi / 4 for i in range(8)]) + C(64, 36, 15, '#ffd23f') + P('M30 78 A15 15 0 0 1 29 48 A19 19 0 0 1 65 46 A16 16 0 0 1 66 78 Z', '#ffffff')),
 'Welcome': ('#3fcfa6', '#0a7a68', '<g transform="rotate(-18 50 54)">' + S('M35 52 V31 M46 48 V23 M57 48 V25 M68 52 V34', '#ffd27a', 9.5) + S('M33 64 L21 52', '#ffd27a', 9.5) + P('M30 48 H72.7 V62 A20 20 0 0 1 52 82 C41 82 36 77 30 68 Z', '#ffd27a') + '</g>' + S('M77 14 A20 20 0 0 1 88 27 M14 62 A20 20 0 0 0 22 78', '#ffffff', 4.5)),
}
def svg(n):
    a, b, body = A[n]
    return (f'<svg width="128" height="128" viewBox="0 0 100 100" xmlns="http://www.w3.org/2000/svg">\n  <defs>\n    <linearGradient id="g" x1="0%" y1="0%" x2="0%" y2="100%">\n'
            f'      <stop offset="0%" stop-color="{a}"/>\n      <stop offset="100%" stop-color="{b}"/>\n    </linearGradient>\n  </defs>\n  <rect width="100" height="100" rx="22" fill="url(#g)"/>\n  '
            + body.replace('><', '>\n  <') + '\n</svg>\n')
if __name__ == '__main__':
    for n in sys.argv[1:] or A:
        with open(f'apps/{n}.xapp/Resources/icon.svg', 'w') as f: f.write(svg(n))
