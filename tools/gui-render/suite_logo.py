"""The Flow Suite logo for the README (docs/flow-suite-logo.png).

Usage: python3 tools/gui-render/suite_logo.py plugins/FlowVocalStrip/Assets/DejaVuSansCondensed-Bold.ttf docs/flow-suite-logo.png
"""
import math, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter
font_path, out = sys.argv[1], sys.argv[2]
S = 2
W, H = 1200*S, 300*S
img = Image.new("RGBA", (W, H), (0,0,0,0))
d = ImageDraw.Draw(img)
# graphite plate with a soft vertical gradient
plate = Image.new("RGBA", (W, H))
pd = ImageDraw.Draw(plate)
for y in range(H):
    t = y / H
    c = tuple(int(a + (b - a) * t) for a, b in zip((44, 42, 40), (24, 23, 22)))
    pd.line([(0, y), (W, y)], fill=c + (255,))
mask = Image.new("L", (W, H), 0)
ImageDraw.Draw(mask).rounded_rectangle([0, 0, W-1, H-1], radius=28*S, fill=255)
img.paste(plate, (0, 0), mask)
d = ImageDraw.Draw(img)
d.rounded_rectangle([3*S, 3*S, W-4*S, H-4*S], radius=26*S, outline=(80, 74, 66, 255), width=2*S)
paint = (228, 221, 210, 255)
ice = (150, 200, 230, 255)
big = ImageFont.truetype(font_path, 150*S)
small = ImageFont.truetype(font_path, 46*S)
x0, base = 80*S, 205*S
d.text((x0, base), "FLOW", font=big, fill=paint, anchor="ls")
fw = d.textlength("FLOW", font=big)
# the Flow mark: three flowing sine strands (same curve as tools/gui-render/flow_assets.py)
wx, wy, ww, amp = x0 + fw + 50*S, 92*S, 420*S, 26*S
for s in range(3):
    pts = []
    for i in range(200):
        t = i / 199
        pts.append((wx + t*ww, wy + s*30*S - amp*math.sin(t*2.2*math.pi + s*0.55)*(0.6 + 0.4*t)))
    d.line(pts, fill=ice, width=int((10 - 2*s)*S), joint="curve")
d.text((wx + 2*S, base + 2*S), "S U I T E", font=small, fill=ice, anchor="ls")
img = img.resize((W//S, H//S), Image.LANCZOS)
img.save(out, optimize=True)
