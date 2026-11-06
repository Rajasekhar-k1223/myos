import os
from PIL import Image, ImageDraw

def create_flag(filename, colors, stripes='h', circle=None):
    width, height = 32, 22
    img = Image.new('RGB', (width, height), (255, 255, 255))
    draw = ImageDraw.Draw(img)
    
    if stripes == 'h':
        # Horizontal stripes
        h_step = height / len(colors)
        for i, color in enumerate(colors):
            draw.rectangle([0, i*h_step, width, (i+1)*h_step], fill=color)
    elif stripes == 'v':
        # Vertical stripes
        w_step = width / len(colors)
        for i, color in enumerate(colors):
            draw.rectangle([i*w_step, 0, (i+1)*w_step, height], fill=color)
    elif stripes == 'us':
        # US Flag mockup
        draw.rectangle([0, 0, width, height], fill=(178,34,52))
        for i in range(1, 13, 2):
            draw.rectangle([0, i*(height/13), width, (i+1)*(height/13)], fill=(255,255,255))
        draw.rectangle([0, 0, width*0.4, height*0.5], fill=(60,59,110))
    elif stripes == 'cn':
        # China mockup
        draw.rectangle([0, 0, width, height], fill=(238,28,37))
        draw.rectangle([4, 4, 10, 10], fill=(255,255,0))
    elif stripes == 'kr':
        # Korea mockup
        draw.rectangle([0, 0, width, height], fill=(255,255,255))
        draw.ellipse([width/2-6, height/2-6, width/2+6, height/2+6], fill=(198,12,48))
    elif stripes == 'jp':
        # Japan mockup
        draw.rectangle([0, 0, width, height], fill=(255,255,255))
        draw.ellipse([width/2-6, height/2-6, width/2+6, height/2+6], fill=(188,0,45))
    elif stripes == 'br':
        # Brazil mockup
        draw.rectangle([0, 0, width, height], fill=(0,156,59))
        draw.polygon([(width/2, 2), (width-2, height/2), (width/2, height-2), (2, height/2)], fill=(255,223,0))
        draw.ellipse([width/2-5, height/2-5, width/2+5, height/2+5], fill=(0,39,118))
    
    if circle:
        c, r = circle['color'], circle['radius']
        draw.ellipse([width/2-r, height/2-r, width/2+r, height/2+r], fill=c)
        
    img.save(filename, format='BMP')

flags = [
    ('us', 'flag_0.bmp'), # English (US)
    ('cn', 'flag_1.bmp'), # Chinese (China)
    ('h', 'flag_2.bmp', [(170,21,27), (241,191,0), (170,21,27)]), # Spanish (Spain)
    ('v', 'flag_3.bmp', [(0,146,70), (255,255,255), (206,43,55)]), # Italian (Italy)
    ('v', 'flag_4.bmp', [(0,85,164), (255,255,255), (239,65,53)]), # French (France)
    ('h', 'flag_5.bmp', [(255,255,255), (0,57,166), (213,43,30)]), # Russian (Russia)
    ('h', 'flag_6.bmp', [(0,0,0), (221,0,0), (255,206,0)]), # German (Germany)
    ('h', 'flag_7.bmp', [(255,153,51), (255,255,255), (19,136,8)], {'color':(0,0,128), 'radius':3}), # Hindi (India)
    ('jp', 'flag_8.bmp'), # Japanese (Japan)
    ('br', 'flag_9.bmp'), # Portuguese (Brazil)
    ('kr', 'flag_10.bmp'), # Korean (Korea)
    ('h', 'flag_11.bmp', [(0,115,47), (255,255,255), (0,0,0)]), # Arabic (UAE)
]

for flag in flags:
    kind = flag[0]
    fname = os.path.join('/home/ubuntu/myos/initrd', flag[1])
    if kind in ('us', 'cn', 'jp', 'kr', 'br'):
        create_flag(fname, [], stripes=kind)
    else:
        colors = flag[2]
        circle = flag[3] if len(flag) > 3 else None
        create_flag(fname, colors, stripes=kind, circle=circle)

print("Generated 12 flags successfully.")
