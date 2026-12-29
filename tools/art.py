#!/usr/bin/env python3
"""Draws our own rescue dogs, badges and buttons as SVG files in data/art.

Only simple shapes: SDL_image has a small SVG reader without text, filters or <use>.
"""
import pathlib

OUT = pathlib.Path(__file__).resolve().parent.parent / "data/art"
LINE = 'stroke="#3b2a20" stroke-width="5" stroke-linejoin="round" stroke-linecap="round"'


def save(name, body, w=256, h=256):
    (OUT / f"{name}.svg").write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">\n{body.strip()}\n</svg>\n')


def helmet(c):
    return f'''<path d="M66 92 C66 30 190 30 190 92 Z" fill="{c}" {LINE}/>
<path d="M116 46 L140 46 L144 92 L112 92 Z" fill="#ffffff" opacity="0.55"/>
<path d="M50 92 L206 92 C206 108 50 108 50 92 Z" fill="{c}" {LINE}/>'''


def cap(c):
    return f'''<path d="M70 88 C70 34 186 34 186 88 Z" fill="{c}" {LINE}/>
<path d="M70 88 C100 74 156 74 186 88 C200 104 56 104 70 88 Z" fill="#2b2f3a" {LINE}/>
<circle cx="128" cy="64" r="12" fill="#ffd23f" {LINE}/>'''


def beanie(c):
    return f'''<circle cx="128" cy="32" r="15" fill="#ffffff" {LINE}/>
<path d="M68 90 C68 34 188 34 188 90 Z" fill="{c}" {LINE}/>
<path d="M60 80 L196 80 L196 100 L60 100 Z" fill="#ffffff" {LINE}/>'''


def goggles(c):
    return f'''<path d="M62 84 L194 84" fill="none" stroke="{c}" stroke-width="18"/>
<circle cx="98" cy="80" r="23" fill="#bfe9ff" {LINE}/><circle cx="158" cy="80" r="23" fill="#bfe9ff" {LINE}/>
<path d="M88 74 L98 66 M148 74 L158 66" stroke="#ffffff" stroke-width="6" fill="none"/>'''


HANGING = "M66 92 C28 84 16 130 30 168 C46 184 66 160 70 128 Z", "M190 92 C228 84 240 130 226 168 C210 184 190 160 186 128 Z"
POINTED = "M64 104 L36 28 L108 72 Z", "M192 104 L220 28 L148 72 Z"
ROUND = "M72 100 C28 96 22 42 60 44 C88 46 98 66 96 82 Z", "M184 100 C228 96 234 42 196 44 C168 46 158 66 160 82 Z"


def dog(name, fur, ear, face, ears, hat, color, spot=None):
    spots = f'<ellipse cx="162" cy="122" rx="27" ry="30" fill="{spot}"/>' if spot else ""
    save(name, f'''
<path d="M70 256 C70 206 186 206 186 256 Z" fill="{color}" {LINE}/>
<path d="{ears[0]}" fill="{ear}" {LINE}/>
<path d="{ears[1]}" fill="{ear}" {LINE}/>
<path d="M128 62 C188 62 202 108 198 146 C194 190 164 212 128 212 C92 212 62 190 58 146 C54 108 68 62 128 62 Z" fill="{fur}" {LINE}/>
{spots}
<path d="M128 130 C158 130 176 150 172 174 C168 198 148 206 128 206 C108 206 88 198 84 174 C80 150 98 130 128 130 Z" fill="{face}"/>
<ellipse cx="100" cy="126" rx="14" ry="18" fill="#ffffff"/><ellipse cx="156" cy="126" rx="14" ry="18" fill="#ffffff"/>
<ellipse cx="103" cy="129" rx="9" ry="13" fill="#2b1d14"/><ellipse cx="153" cy="129" rx="9" ry="13" fill="#2b1d14"/>
<circle cx="106" cy="123" r="4" fill="#ffffff"/><circle cx="156" cy="123" r="4" fill="#ffffff"/>
<path d="M112 178 C116 204 140 204 144 178 Z" fill="#f2738c" {LINE}/>
<path d="M100 172 C108 184 122 184 128 172 C134 184 148 184 156 172" fill="none" {LINE}/>
<path d="M112 150 C112 142 144 142 144 150 C144 160 134 166 128 166 C122 166 112 160 112 150 Z" fill="#2b1d14"/>
<path d="M78 210 C104 226 152 226 178 210" fill="none" stroke="#ffd23f" stroke-width="14" stroke-linecap="round"/>
<circle cx="128" cy="232" r="15" fill="#ffd23f" {LINE}/>
{hat}''')


OUT.mkdir(parents=True, exist_ok=True)
dog("dog-count", "#c98b4b", "#8a5a2b", "#fff1dc", HANGING, helmet("#e8452c"), "#e8452c")
dog("dog-more", "#9aa3ad", "#5f6872", "#ffffff", POINTED, helmet("#ffb300"), "#ffb300")
dog("dog-pattern", "#ffffff", "#3a3a3a", "#ffffff", HANGING, beanie("#7b4fd0"), "#7b4fd0", "#3a3a3a")
dog("dog-odd", "#5b4033", "#3b2a20", "#e8c39a", ROUND, cap("#2f7de1"), "#2f7de1")
dog("dog-shadow", "#4a4a55", "#2d2d35", "#d9d9e2", POINTED, goggles("#23b5a5"), "#23b5a5")
dog("dog-rhyme", "#f3d9a4", "#d9ab5c", "#ffffff", HANGING, beanie("#ef5da8"), "#ef5da8")
dog("dog-sound", "#e6a157", "#ffffff", "#ffffff", ROUND, goggles("#f26b21"), "#f26b21")
dog("dog-syllable", "#d8c0a8", "#a07c5c", "#ffffff", ROUND, cap("#36a852"), "#36a852", "#a07c5c")
dog("dog-trace", "#f6efe6", "#c98b4b", "#ffffff", POINTED, helmet("#11a4d4"), "#11a4d4", "#c98b4b")
dog("dog-order", "#b9835a", "#7a4f30", "#fbe6cf", ROUND, beanie("#e0a100"), "#e0a100")
dog("dog-dots", "#ececf2", "#8d93a5", "#ffffff", HANGING, cap("#d8263b"), "#d8263b", "#8d93a5")
dog("dog-paint", "#e9c46a", "#b9832f", "#fff6df", POINTED, beanie("#2aa198"), "#2aa198")
dog("dog-plus", "#d98e5f", "#a85c32", "#fff1dc", POINTED, cap("#e8452c"), "#e8452c")
dog("dog-pairs", "#c9ccd6", "#6f7485", "#ffffff", ROUND, helmet("#7b4fd0"), "#7b4fd0", "#6f7485")
dog("dog-maze", "#f0c987", "#a86f32", "#ffffff", HANGING, goggles("#36a852"), "#36a852")
dog("dog-sudoku", "#6b4a3a", "#3f2a20", "#f0d2ae", POINTED, beanie("#2f7de1"), "#2f7de1")

bone = ("M84 104 C40 104 40 52 76 56 C80 20 128 34 112 72 L184 144 C222 128 236 176 200 180 C204 216 152 216 152 172 L84 104 Z")
save("bone", f'<path d="{bone}" fill="#fff6df" {LINE}/>')
save("bone-empty", f'<path d="{bone}" fill="#ffffff" opacity="0.35"/>')

BUTTON = '<circle cx="128" cy="128" r="116" fill="{}" stroke="#ffffff" stroke-width="12"/>'
save("home", BUTTON.format("#e8452c") + '''
<path d="M128 54 L204 124 L182 124 L182 192 L146 192 L146 148 L110 148 L110 192 L74 192 L74 124 L52 124 Z" fill="#ffffff"/>''')
save("quit", BUTTON.format("#e8452c") + '''
<path d="M84 84 L172 172 M172 84 L84 172" fill="none" stroke="#ffffff" stroke-width="28" stroke-linecap="round"/>''')
save("speaker", BUTTON.format("#2f7de1") + '''
<path d="M60 104 L92 104 L132 68 L132 188 L92 152 L60 152 Z" fill="#ffffff"/>
<path d="M154 100 C168 116 168 140 154 156 M176 80 C202 108 202 148 176 176" fill="none" stroke="#ffffff" stroke-width="14" stroke-linecap="round"/>''')

FRAME = '<path d="M14 54 L242 54 L242 202 L14 202 Z" fill="none" stroke="#ffffff" stroke-width="14" stroke-linejoin="round"/>'
save("flag-de", '''
<path d="M14 54 L242 54 L242 104 L14 104 Z" fill="#2b2b2b"/><path d="M14 103 L242 103 L242 153 L14 153 Z" fill="#dd2b1c"/>
<path d="M14 152 L242 152 L242 202 L14 202 Z" fill="#ffce1f"/>''' + FRAME)
save("flag-en", '''
<path d="M14 54 L242 54 L242 202 L14 202 Z" fill="#1f3f8f"/>
<path d="M14 54 L242 202 M242 54 L14 202" fill="none" stroke="#ffffff" stroke-width="28"/>
<path d="M14 54 L242 202 M242 54 L14 202" fill="none" stroke="#d8263b" stroke-width="10"/>
<path d="M128 54 L128 202 M14 128 L242 128" fill="none" stroke="#ffffff" stroke-width="46"/>
<path d="M128 54 L128 202 M14 128 L242 128" fill="none" stroke="#d8263b" stroke-width="26"/>''' + FRAME)

save("badge-more", '''
<circle cx="70" cy="128" r="30" fill="#e8452c"/>
<circle cx="150" cy="86" r="30" fill="#2f7de1"/><circle cx="212" cy="86" r="30" fill="#2f7de1"/>
<circle cx="150" cy="170" r="30" fill="#2f7de1"/><circle cx="212" cy="170" r="30" fill="#2f7de1"/>''')
save("badge-order", '''
<circle cx="36" cy="172" r="20" fill="#36a852"/><circle cx="98" cy="154" r="36" fill="#36a852"/>
<circle cx="194" cy="134" r="56" fill="#36a852"/>''')
save("badge-dots", '''
<path d="M44 196 L84 76 L172 52 L214 150" fill="none" stroke="#2f7de1" stroke-width="12" stroke-linecap="round" stroke-linejoin="round"/>
<path d="M214 150 L44 196" fill="none" stroke="#b9c6d8" stroke-width="8"/>
<circle cx="44" cy="196" r="20" fill="#e8452c"/><circle cx="84" cy="76" r="20" fill="#e8452c"/>
<circle cx="172" cy="52" r="20" fill="#e8452c"/><circle cx="214" cy="150" r="20" fill="#e8452c"/>''')
STAR = '<path d="M128 22 L160 92 L236 100 L180 152 L196 228 L128 190 L60 228 L76 152 L20 100 L96 92 Z" fill="{}" stroke="{}" stroke-width="12" stroke-linejoin="round"/>'
save("star", STAR.format("#ffc21a", "#d98a00"))
save("star-empty", STAR.format("#ffffff", "#b9c0cc"))
save("badge-pattern", '''
<circle cx="44" cy="128" r="28" fill="#e8452c"/><path d="M76 102 L128 102 L128 154 L76 154 Z" fill="#2f7de1"/>
<circle cx="164" cy="128" r="28" fill="#e8452c"/><path d="M198 102 L250 102 L250 154 L198 154 Z" fill="#cfd8e6"/>''')
save("badge-plus", '''
<path d="M66 40 L66 136 M18 88 L114 88 M146 172 L238 172" fill="none" stroke="#2f7de1" stroke-width="26" stroke-linecap="round"/>
<path d="M200 36 L60 224" fill="none" stroke="#b9c6d8" stroke-width="10" stroke-linecap="round"/>''')
save("badge-pairs", '''
<path d="M18 60 L118 60 L118 196 L18 196 Z" fill="#ffffff" stroke="#2f7de1" stroke-width="12" stroke-linejoin="round"/>
<path d="M138 60 L238 60 L238 196 L138 196 Z" fill="#ffffff" stroke="#2f7de1" stroke-width="12" stroke-linejoin="round"/>
<circle cx="68" cy="128" r="30" fill="#e8452c"/><circle cx="188" cy="128" r="30" fill="#e8452c"/>''')
save("badge-maze", '''
<path d="M90 28 L228 28 L228 228 L28 228 L28 28 M28 90 L128 90 L128 150 M178 28 L178 178 L78 178 L78 134" fill="none" stroke="#28323f" stroke-width="16" stroke-linecap="round" stroke-linejoin="round"/>''')
save("badge-sudoku", '''
<path d="M28 28 L228 28 L228 228 L28 228 Z M95 28 L95 228 M161 28 L161 228 M28 95 L228 95 M28 161 L228 161" fill="#ffffff" stroke="#28323f" stroke-width="10" stroke-linejoin="round"/>
<circle cx="61" cy="61" r="20" fill="#e8452c"/><circle cx="128" cy="128" r="20" fill="#e8452c"/>
<circle cx="194" cy="61" r="20" fill="#36a852"/><circle cx="61" cy="194" r="20" fill="#36a852"/>
<circle cx="128" cy="61" r="20" fill="#2f7de1"/><circle cx="194" cy="194" r="20" fill="#ffc21a"/>''')
star = "M{0} 60 L{1} 112 L{2} 114 L{3} 148 L{4} 202 L{0} 172 L{5} 202 L{6} 148 L{7} 114 L{8} 112 Z"
save("badge-shadow", "".join(
    f'<path d="{star.format(x, x + 17, x + 60, x + 26, x + 38, x - 38, x - 26, x - 60, x - 17)}" fill="{c}"/>'
    for x, c in ((172, "#4a4a55"), (84, "#ffc21a"))))

save("background", '''
<path d="M0 0 L1024 0 L1024 768 L0 768 Z" fill="#8fd8ff"/>
<path d="M0 300 L1024 300 L1024 768 L0 768 Z" fill="#b5e7ff"/>
<circle cx="900" cy="150" r="70" fill="#ffe066"/>
<path d="M150 170 C150 130 210 120 225 150 C250 120 310 140 300 175 C330 180 325 215 295 215 L165 215 C125 215 125 175 150 170 Z" fill="#ffffff"/>
<path d="M560 110 C560 80 610 72 622 96 C645 74 690 88 682 116 C706 122 702 148 678 148 L572 148 C540 148 540 114 560 110 Z" fill="#ffffff"/>
<path d="M0 520 C180 400 340 440 520 520 C700 440 860 420 1024 510 L1024 768 L0 768 Z" fill="#7fcf5f"/>
<path d="M0 620 C240 540 520 600 700 620 C860 590 960 590 1024 610 L1024 768 L0 768 Z" fill="#5fb848"/>
<path d="M790 470 L800 320 L850 320 L860 470 Z" fill="#c98b4b"/>
<path d="M766 320 L884 320 L870 260 L780 260 Z" fill="#e8452c"/>
<path d="M758 262 L825 210 L892 262 Z" fill="#2f7de1"/>
<path d="M798 274 L852 274 L856 306 L794 306 Z" fill="#dff5ff"/>
<path d="M825 212 L825 160 L866 176 L825 192 Z" fill="#ffd23f" stroke="#3b2a20" stroke-width="4"/>''', 1024, 768)
