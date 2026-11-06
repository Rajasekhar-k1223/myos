import os
import math
from PIL import Image, ImageDraw, ImageFilter

def create_globe(filename):
    width, height = 120, 120
    # Background color matches the dark space
    bg_color = (8, 12, 16)
    img = Image.new('RGB', (width, height), bg_color)
    draw = ImageDraw.Draw(img)

    cx, cy = width // 2, height // 2
    r = 30

    # 1. Draw glowing aura
    for i in range(r + 15, r, -1):
        alpha = int(((r + 15 - i) / 15.0) * 100)
        c = (8 + alpha, 12 + int(alpha * 1.5), 16 + alpha * 2)
        draw.ellipse([cx - i, cy - i, cx + i, cy + i], fill=c)

    # 2. Draw base globe (ocean)
    draw.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(80, 150, 255))
    
    # 3. Draw continents (simplified blobs for mockup feel)
    draw.ellipse([cx - 24, cy - 18, cx - 6, cy + 6], fill=(220, 240, 255))
    draw.ellipse([cx + 3, cy - 24, cx + 27, cy + 3], fill=(220, 240, 255))
    draw.ellipse([cx - 12, cy + 6, cx + 6, cy + 24], fill=(220, 240, 255))
    draw.ellipse([cx + 12, cy + 6, cx + 24, cy + 18], fill=(220, 240, 255))

    # Inner shadow / shading
    for i in range(r, r - 10, -1):
        alpha = int((i - (r - 10)) / 10.0 * 80)
        c = (80 - alpha, 150 - alpha, 255 - alpha)
        draw.ellipse([cx - i, cy - i, cx + i, cy + i], outline=c, width=2)

    # 4. Draw orbital rings
    draw.ellipse([cx - 45, cy - 10, cx + 45, cy + 10], outline=(100, 180, 255), width=1)
    
    # Generate an angled ring
    ring2 = Image.new('RGBA', (width, height), (0, 0, 0, 0))
    d2 = ImageDraw.Draw(ring2)
    d2.ellipse([cx - 45, cy - 10, cx + 45, cy + 10], outline=(100, 180, 255, 200), width=1)
    ring2 = ring2.rotate(30, center=(cx, cy))
    img.paste(ring2, (0, 0), ring2)

    img.save(filename, format='BMP')

create_globe('/home/ubuntu/myos/initrd/globe.bmp')
print("Generated globe.bmp")
