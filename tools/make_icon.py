#!/usr/bin/env python3
# RockBox Launcher 图标生成：琥珀圆角方块 + 白色 R，和界面右上角角标同一套视觉
# 角标在程序里就是 S(18) 的方块、圆角 S(4)、填充 #F0A43C、白字 R，所以这里按 4/18 的圆角比例走
from PIL import Image, ImageDraw, ImageFont

S = 1024
ACCENT = (240, 164, 60, 255)
WHITE = (255, 255, 255, 255)
RAD = int(S * 4 / 18)          # 圆角比例 = 界面角标 4/18

img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
d.rounded_rectangle((0, 0, S - 1, S - 1), radius=RAD, fill=ACCENT)

# 白色 R：字面高度取 0.65S（对齐界面角标里 R 占方块的比例），按墨迹包围盒居中，避免字体自带上伸留白导致偏下
font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", int(S * 0.78))
mask = Image.new("L", (S, S), 0)
md = ImageDraw.Draw(mask)
md.text((S // 2, S // 2), "R", font=font, fill=255, anchor="mm")
bbox = mask.getbbox()
mw, mh = bbox[2] - bbox[0], bbox[3] - bbox[1]
target_h = int(S * 0.65)
# 按目标高度重画一次，再平移居中
font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", int(int(S * 0.78) * target_h / mh))
mask = Image.new("L", (S, S), 0)
md = ImageDraw.Draw(mask)
md.text((S // 2, S // 2), "R", font=font, fill=255, anchor="mm")
bbox = mask.getbbox()
mw, mh = bbox[2] - bbox[0], bbox[3] - bbox[1]
glyph = Image.new("L", (mw, mh), 0)
glyph.paste(mask.crop(bbox), (0, 0))
gx = (S - mw) // 2
gy = (S - mh) // 2
img.paste(Image.new("RGBA", (mw, mh), WHITE), (gx, gy), glyph)

img.save("res/rockbox-1024.png")

sizes = [256, 128, 64, 48, 32, 24, 16]
icons = [img.resize((n, n), Image.LANCZOS) for n in sizes]
icons[0].save("res/rockbox.ico", format="ICO",
              sizes=[(n, n) for n in sizes],
              append_images=icons[1:])

prev = Image.new("RGBA", (sum(sizes) + 10 * len(sizes), 256), (245, 246, 248, 255))
x = 0
for ic, n in zip(icons, sizes):
    prev.paste(ic, (x, 0), ic)
    x += n + 10
prev.save("res/rockbox-preview.png")
print("ok", sizes, "rad", RAD)
