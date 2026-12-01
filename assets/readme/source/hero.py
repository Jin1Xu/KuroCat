import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
lang = sys.argv[1]  # en | zh | ru   usage: python3 hero.py en ../hero.svg
out = sys.argv[2]
# optional 3rd arg "og": full-bleed 1200x630 social card for the website (og:image)
OG = len(sys.argv) > 3 and sys.argv[3] == "og"
H, OFF, RX = (630, 105, 0) if OG else (420, 0, 28)
INK="#16161A"; EYE="#CAF240"; CAP="#F4F2EA"; ORG="#F6B027"; BEZ="#1E1E22"
SANS="-apple-system, BlinkMacSystemFont, 'Segoe UI', 'PingFang SC', 'Microsoft YaHei', 'Noto Sans CJK SC', sans-serif"
MONO="ui-monospace, SFMono-Regular, Menlo, Consolas, monospace"
T = {
 "en": dict(eyebrow="DESKTOP CAT PET · INPUT OVERLAY",
            l1="A tiny native black cat that types,", l2="mouses and games right along with you.",
            meta="~802 KB · no Electron · 100% local",
            desc="KuroCat: a black cat wearing headphones sits at a keyboard, pressing Fn and F1, with a mouse beside it. Native desktop pet for macOS, Windows and Linux."),
 "zh": dict(eyebrow="桌面猫咪 · 键鼠全状态映射",
            l1="一只陪你打字、玩鼠标、", l2="打游戏的原生小黑猫。",
            meta="~802 KB · 非 Electron · 纯本地",
            desc="KuroCat：一只戴着耳机的小黑猫坐在键盘后，正按下 Fn 和 F1 键，旁边放着鼠标。支持 macOS、Windows、Linux 的原生桌面宠物。"),
 "ru": dict(eyebrow="КОТ-ПИТОМЕЦ · ОВЕРЛЕЙ КЛАВИАТУРЫ И МЫШИ",
            l1="Крошечный нативный чёрный кот:", l2="печатает, кликает и играет вместе с вами.",
            meta="~802 КБ · без Electron · всё локально",
            desc="KuroCat: чёрный кот в наушниках сидит за клавиатурой и нажимает Fn и F1, рядом лежит мышь. Нативный питомец для рабочего стола macOS, Windows и Linux."),
}[lang]
o=[]
a=o.append
a(f'''<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="{H}" viewBox="0 0 1200 {H}" role="img" aria-labelledby="title desc">
  <title id="title">KuroCat</title>
  <desc id="desc">{T["desc"]}</desc>
  <defs>
    <linearGradient id="desk" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0" stop-color="#D5DAD4"/>
      <stop offset="1" stop-color="#B9C0BA"/>
    </linearGradient>
    <radialGradient id="glow">
      <stop offset="0" stop-color="{EYE}" stop-opacity="0.75"/>
      <stop offset="1" stop-color="{EYE}" stop-opacity="0"/>
    </radialGradient>
    <clipPath id="frame"><rect width="1200" height="420" rx="{RX}"/></clipPath>
  </defs>

  <rect width="1200" height="{H}" rx="{RX}" fill="url(#desk)"/>
  <g transform="translate(0 {OFF})">
''')
# ---------- title block
tsize = 112
a(f'''  <g id="title-block" font-family="{SANS}">
    <text x="64" y="84" font-family="{MONO}" font-size="18" font-weight="600" letter-spacing="2.4" fill="#4A504C">{T["eyebrow"]}</text>
    <text x="58" y="196" font-size="{tsize}" font-weight="900" letter-spacing="-4" fill="{INK}">KuroCat</text>
    <text x="64" y="246" font-size="29" font-weight="600" fill="#1E211F">{T["l1"]}</text>
    <text x="64" y="284" font-size="29" font-weight="600" fill="#1E211F">{T["l2"]}</text>
''')
# platform keycaps
x=64
for label,w in (("macOS",104),("Windows",124),("Linux / UOS",156)):
    a(f'''    <g transform="translate({x} 312)">
      <rect y="4" width="{w}" height="40" rx="9" fill="{INK}"/>
      <rect width="{w}" height="38" rx="9" fill="{CAP}" stroke="{INK}" stroke-width="2"/>
      <text x="{w/2}" y="26" text-anchor="middle" font-size="19" font-weight="600" fill="{INK}">{label}</text>
    </g>
''')
    x+=w+12
a(f'''    <text x="64" y="388" font-family="{MONO}" font-size="18" fill="#4A504C">{T["meta"]}</text>
  </g>
''')
# ---------- cat scene (headphone cat shared with the app icon, see catart.py)
import catart
S, TX, TY = 0.28, 754, -22          # place catart source space into the hero
a('  <g id="cat-scene" clip-path="url(#frame)">\n')
# tail behind the body
a(f'    <path d="M990 262 C1048 262 1068 240 1082 222 C1092 208 1104 204 1110 212" fill="none" stroke="{catart.INK}" stroke-width="20" stroke-linecap="round"/>\n')
a(f'    <g transform="translate({TX} {TY}) scale({S})">\n{catart.body()}\n{catart.headphones()}\n{catart.face()}\n{catart.notes()}\n    </g>\n')
# mouse, left of the keyboard
a(f'    <g transform="translate(641 -112) scale(0.45)">\n{catart.mouse()}\n    </g>\n')

# keyboard with legends (decorative)
kx, ky, kw, kh = 786, 280, 352, 112
a(f'    <g id="keyboard" transform="rotate(3 {kx+kw/2} {ky+kh/2})" font-family="{SANS}">\n')
a(f'      <rect x="{kx+3}" y="{ky+8}" width="{kw}" height="{kh}" rx="13" fill="#000" opacity="0.16"/>\n')
a(f'      <rect x="{kx}" y="{ky}" width="{kw}" height="{kh}" rx="13" fill="{BEZ}"/>\n')
rows = [
  [("←",1),("↑",1),("→",1),("⌥",1),("⌘",1)] + [("",1)]*9,
  [(c,1) for c in "!1234567890-="] + [("",1)],
  [("⇥",1.5,ORG)] + [(c,1) for c in "QWERTYUIOP[]"] + [("",0.5)],
  [("\\",1.2)] + [(c,1) for c in "ASDFGHJKL;'"] + [("",1.8)],
  [("",1.4)] + [(c,1) for c in "ZXCVBNM,./"] + [("",1.1),("ESC",1.5,ORG)],
]
cols, pad, gap = 14, 9, 3
uw = (kw-2*pad-(cols-1)*gap)/cols
uh = (kh-2*pad-4*gap)/5
glow = {(2,6),(3,5),(1,9)}
for r,row in enumerate(rows):
    tot = sum(k[1] for k in row); x = kx+pad
    y = ky+pad+r*(uh+gap)
    for i,k in enumerate(row):
        u = k[1]*cols/tot
        w = u*uw+(u-1)*gap
        fill = k[2] if len(k) > 2 else CAP
        a(f'      <rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{uh:.1f}" rx="3" fill="{fill}"/>\n')
        if (r,i) in glow:
            a(f'      <ellipse cx="{x+w/2:.1f}" cy="{y+uh/2:.1f}" rx="30" ry="18" fill="url(#glow)"/>\n')
        if k[0]:
            fs = 8 if len(k[0]) > 1 else 10
            a(f'      <text x="{x+w/2:.1f}" y="{y+uh/2+3.6:.1f}" text-anchor="middle" font-size="{fs}" font-weight="600" fill="#3A3B3F">{k[0]}</text>\n')
        x += w+gap
a('    </g>\n')

# front legs reaching down to the keys
for (x1,y1,x2,y2) in ((914,226,930,316),(952,226,1000,294)):
    a(f'    <path d="M{x1} {y1} L{x2} {y2}" stroke="{catart.INK}" stroke-width="24" stroke-linecap="round"/>\n')
a(f'    <g stroke="#7A7E82" stroke-width="2.4" stroke-linecap="round" fill="none">\n'
  f'      <path d="M906 214 L918 272"/>\n      <path d="M948 214 L972 262"/>\n    </g>\n')
a(f'    <ellipse cx="932" cy="320" rx="14" ry="11" fill="{catart.INK}"/>\n')
a(f'    <ellipse cx="1002" cy="297" rx="14" ry="11" fill="{catart.INK}"/>\n')

# keycap popups for the pressed keys
for (cx, cy, rot, ch) in ((946, 268, -3, "Fn"), (1104, 286, 6, "F1")):
    a(f'''    <g transform="translate({cx} {cy}) rotate({rot})" font-family="{SANS}">
      <rect x="-25" y="-21" width="50" height="46" rx="10" fill="{catart.INK}"/>
      <rect x="-25" y="-24" width="50" height="45" rx="10" fill="#FFFFFF" stroke="{catart.INK}" stroke-width="3"/>
      <text x="0" y="6" text-anchor="middle" font-size="21" font-weight="700" fill="{catart.INK}">{ch}</text>
    </g>
''')
a('  </g>\n  </g>\n</svg>\n')
open(out,"w").write("".join(o))
