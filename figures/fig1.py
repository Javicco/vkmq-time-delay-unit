# Fig. 1 for one column (7.5 cm): vertical layout, large type
W, H = 640, 770
F = "Times New Roman, 'Liberation Serif', serif"
o = []; a = o.append
def esc(s): return s.replace("&", "&amp;").replace("<", "&lt;")
def t(x, y, s, size=21, anchor="middle", weight="normal", italic=False):
    a(f'<text x="{x}" y="{y}" font-family="{F}" font-size="{size}" text-anchor="{anchor}" font-weight="{weight}" '
      f'{"font-style=\"italic\"" if italic else ""} fill="#000">{esc(s)}</text>')
def box(x, y, w, h, lines, fill="#fff"):
    a(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="{fill}" stroke="#000" stroke-width="2"/>')
    n = len(lines); y0 = y + h / 2 - (n - 1) * 12.5 + 7
    for i, s in enumerate(lines):
        t(x + w / 2, y0 + i * 25, s, 21, weight="bold" if i == 0 else "normal")
    return dict(l=x, r=x + w, t=y, b=y + h, cx=x + w / 2, cy=y + h / 2)
def line(pts, arrow=True, dash=False, both=False):
    d = "M" + " L".join(f"{x},{y}" for x, y in pts)
    a(f'<path d="{d}" fill="none" stroke="#000" stroke-width="2" {"stroke-dasharray=\"9 6\"" if dash else ""} '
      f'{"marker-end=\"url(#ar)\"" if arrow else ""} {"marker-start=\"url(#ar)\"" if both else ""}/>')
def lab(x, y, s, anchor="start"):
    t(x, y, s, 19, anchor, italic=True)

a(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">')
a('<defs><marker id="ar" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="8" markerHeight="8" '
  'orient="auto-start-reverse"><path d="M0,1 L10,5 L0,9 z" fill="#000"/></marker></defs>')
a(f'<rect width="{W}" height="{H}" fill="#fff"/>')

# socket strip on top
a('<rect x="10" y="10" width="620" height="78" fill="#f0f0f0" stroke="#000" stroke-width="2"/>')
t(320, 36, "Socket of the BVMSh (unchanged wiring)", 21, weight="bold")
t(105, 72, "11, 12, 13 supply", 19); t(310, 72, "31 … 73 jumpers", 19); t(540, 72, "XT1 relay", 19)

P = box(20, 150, 260, 92, ["Power supply", "protection, DC-DC,", "UVLO 9 V"])
S = box(340, 150, 230, 92, ["Jumper scanner", "9 lines, 1 kΩ each"])
A = box(20, 330, 260, 120, ["Channel A", "ESP32, crystal", "40 MHz; timing,", "scan, PWM"], fill="#eaf0f8")
B = box(340, 330, 230, 120, ["Channel B", "STM32G030, RC", "clock; own timer,", "grant (EN_B)"], fill="#eaf0f8")
O = box(130, 560, 380, 110, ["Dynamic output", "VT2 (grant) · VT1 (PWM)", "T1 · bridge · C"], fill="#fdf3e3")

line([(105, 88), (105, P["t"])])
line([(310, 88), (310, 120), (S["cx"], 120), (S["cx"], S["t"])], arrow=True)
line([(P["cx"] - 40, P["b"]), (P["cx"] - 40, A["t"])]); lab(P["cx"] - 32, 292, "3.3 V")
line([(P["r"], 225), (310, 225), (310, 300), (390, 300), (390, B["t"])])
line([(A["r"] - 30, A["t"]), (A["r"] - 30, 270), (S["l"] + 30, 270), (S["l"] + 30, S["b"])], both=True)
lab(258, 318, "scan")
line([(S["r"] - 40, S["b"]), (S["r"] - 40, B["t"])]); lab(S["r"] - 48, 292, "observe", "end")
line([(A["r"], 380), (B["l"], 380)], both=True)
lab(310, 412, "UART,", "middle"); lab(310, 434, "CRC-8", "middle")
line([(A["cx"], A["b"]), (A["cx"], O["t"])]); lab(A["cx"] + 8, 505, "PWM 20 kHz")
line([(B["cx"] + 40, B["b"]), (B["cx"] + 40, 530), (430, 530), (430, O["t"])]); lab(B["cx"] + 48, 505, "EN_B")
line([(O["l"], 640), (60, 640), (60, A["b"])], dash=True); lab(68, 620, "I sense")
line([(P["l"], 196), (6, 196), (6, 700), (O["cx"] - 60, 700), (O["cx"] - 60, O["b"])])
lab(26, 725, "U_in (output power)")
line([(O["r"], 615), (605, 615), (605, 88)])
lab(630, 700, "DC to relay", "end"); lab(630, 722, "only while PWM", "end"); lab(630, 744, "is present", "end")
a('</svg>')
open('fig1.svg', 'w').write('\n'.join(o))
