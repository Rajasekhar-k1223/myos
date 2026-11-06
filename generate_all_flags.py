import os
from PIL import Image, ImageDraw

def create_flag(filename, colors, stripes='h', circle=None):
    width, height = 32, 32
    bg_color = (26, 30, 41) # Match lv_color_hex(0x1A1E29)
    img = Image.new('RGB', (width, height), bg_color)
    
    # Create a circular mask
    mask = Image.new('L', (width, height), 0)
    draw_mask = ImageDraw.Draw(mask)
    draw_mask.ellipse([1, 1, width-1, height-1], fill=255)
    
    # Create the actual flag image
    flag_img = Image.new('RGB', (width, height), (255, 255, 255))
    draw = ImageDraw.Draw(flag_img)
    
    if stripes == 'h' and len(colors) > 0:
        h_step = height / len(colors)
        for i, color in enumerate(colors):
            draw.rectangle([0, i*h_step, width, (i+1)*h_step], fill=color)
    elif stripes == 'v' and len(colors) > 0:
        w_step = width / len(colors)
        for i, color in enumerate(colors):
            draw.rectangle([i*w_step, 0, (i+1)*w_step, height], fill=color)
    elif stripes == 'us':
        draw.rectangle([0, 0, width, height], fill=(178,34,52))
        for i in range(1, 13, 2):
            draw.rectangle([0, i*(height/13), width, (i+1)*(height/13)], fill=(255,255,255))
        draw.rectangle([0, 0, width*0.4, height*0.5], fill=(60,59,110))
    elif stripes == 'cn':
        draw.rectangle([0, 0, width, height], fill=(238,28,37))
        draw.rectangle([4, 4, 10, 10], fill=(255,255,0))
    elif stripes == 'kr':
        draw.rectangle([0, 0, width, height], fill=(255,255,255))
        draw.ellipse([width/2-6, height/2-6, width/2+6, height/2+6], fill=(198,12,48))
    elif stripes == 'jp':
        draw.rectangle([0, 0, width, height], fill=(255,255,255))
        draw.ellipse([width/2-6, height/2-6, width/2+6, height/2+6], fill=(188,0,45))
    elif stripes == 'br':
        draw.rectangle([0, 0, width, height], fill=(0,156,59))
        draw.polygon([(width/2, 2), (width-2, height/2), (width/2, height-2), (2, height/2)], fill=(255,223,0))
        draw.ellipse([width/2-5, height/2-5, width/2+5, height/2+5], fill=(0,39,118))
    elif stripes == 'solid':
        draw.rectangle([0, 0, width, height], fill=colors[0])
    
    if circle:
        c, r = circle['color'], circle['radius']
        draw.ellipse([width/2-r, height/2-r, width/2+r, height/2+r], fill=c)
        
    # Paste flag onto background using the circular mask
    img.paste(flag_img, (0, 0), mask)
    
    img.save(filename, format='BMP')

# 120 Languages!
LANGUAGES = [
    ("English", "United States"),
    ("中文 (简体)", "China"),
    ("Español", "España"),
    ("Italiano", "Italia"),
    ("Français", "France"),
    ("Россия", "Россия"),
    ("Deutsch", "Deutschland"),
    ("Русский", "Россия"),
    ("日本語", "日本"),
    ("Português", "Brasil"),
    ("中文 (简体)", "China"),
    ("Arabic", "(العربية)"),
    ("Bengali", "Bangladesh"),
    ("Urdu", "Pakistan"),
    ("Indonesian", "Indonesia"),
    ("Swahili", "East Africa"),
    ("Marathi", "India"),
    ("Telugu", "India"),
    ("Turkish", "Turkey"),
    ("Tamil", "India"),
    ("Yue", "China"),
    ("Vietnamese", "Vietnam"),
    ("Tagalog", "Philippines"),
    ("Wu", "China"),
    ("Persian", "Iran"),
    ("Hausa", "Nigeria"),
    ("Javanese", "Indonesia"),
    ("Punjabi", "India/Pakistan"),
    ("Gujarati", "India"),
    ("Thai", "Thailand"),
    ("Amharic", "Ethiopia"),
    ("Kannada", "India"),
    ("Oromo", "Ethiopia"),
    ("Malayalam", "India"),
    ("Sundanese", "Indonesia"),
    ("Igbo", "Nigeria"),
    ("Uzbek", "Uzbekistan"),
    ("Sindhi", "Pakistan"),
    ("Yoruba", "Nigeria"),
    ("Somali", "Somalia"),
    ("Malay", "Malaysia"),
    ("Nepali", "Nepal"),
    ("Odia", "India"),
    ("Maithili", "India"),
    ("Burmese", "Myanmar"),
    ("Sichuan Yi", "China"),
    ("Serbo-Croatian", "Balkans"),
    ("Awadhi", "India"),
    ("Bhojpuri", "India"),
    ("Assamese", "India"),
    ("Cebuano", "Philippines"),
    ("Chittagonian", "Bangladesh"),
    ("Akan", "Ghana"),
    ("Ilokano", "Philippines"),
    ("Hiligaynon", "Philippines"),
    ("Rwanda", "Rwanda"),
    ("Zhuang", "China"),
    ("Turkmen", "Turkmenistan"),
    ("Kurdish", "Kurdistan"),
    ("Bavarian", "Germany"),
    ("South Azerbaijani", "Iran"),
    ("Malagasy", "Madagascar"),
    ("Santali", "India"),
    ("Uyghur", "China"),
    ("Khmer", "Cambodia"),
    ("Shona", "Zimbabwe"),
    ("Chewa", "Malawi"),
    ("Haitian Creole", "Haiti"),
    ("Quechua", "Peru"),
    ("Kazakh", "Kazakhstan"),
    ("Sylheti", "Bangladesh"),
    ("Zulu", "South Africa"),
    ("Czech", "Czech Republic"),
    ("Kinyarwanda", "Rwanda"),
    ("Dhundhari", "India"),
    ("Swedish", "Sweden"),
    ("Hmong", "China/Vietnam"),
    ("Shughni", "Tajikistan"),
    ("Tatar", "Russia"),
    ("Balochi", "Pakistan/Iran"),
    ("Mossi", "Burkina Faso"),
    ("Fula", "West Africa"),
    ("Bambara", "Mali"),
    ("Sango", "CAR"),
    ("Xhosa", "South Africa"),
    ("Albanian", "Albania"),
    ("Afrikaans", "South Africa"),
    ("Mongolian", "Mongolia"),
    ("Catalan", "Spain"),
    ("Galician", "Spain"),
    ("Basque", "Spain"),
    ("Belarusian", "Belarus"),
    ("Slovak", "Slovakia"),
    ("Lithuanian", "Lithuania"),
    ("Latvian", "Latvia"),
    ("Estonian", "Estonia"),
    ("Macedonian", "North Macedonia"),
    ("Bulgarian", "Bulgaria"),
    ("Greek", "Greece"),
    ("Armenian", "Armenia"),
    ("Georgian", "Georgia"),
    ("Hebrew", "Israel"),
    ("Maltese", "Malta"),
    ("Irish", "Ireland"),
    ("Welsh", "Wales"),
    ("Scottish Gaelic", "Scotland"),
    ("Manx", "Isle of Man"),
    ("Cornish", "Cornwall"),
    ("Breton", "France"),
    ("Occitan", "France"),
    ("Corsican", "France"),
    ("Sardinian", "Italy"),
    ("Sicilian", "Italy"),
    ("Neapolitan", "Italy"),
    ("Venetian", "Italy"),
    ("Friulian", "Italy"),
    ("Lombard", "Italy"),
    ("Piedmontese", "Italy"),
    ("Romansh", "Switzerland"),
    ("Luxembourgish", "Luxembourg")
]

# Old 12 flags configurations
flags_conf = [
    ('us', []), # English (US)
    ('cn', []), # Chinese (China)
    ('h', [(170,21,27), (241,191,0), (170,21,27)]), # Spanish (Spain)
    ('v', [(0,146,70), (255,255,255), (206,43,55)]), # Italian (Italy)
    ('v', [(0,85,164), (255,255,255), (239,65,53)]), # French (France)
    ('h', [(255,255,255), (0,57,166), (213,43,30)]), # Russian (Russia)
    ('h', [(0,0,0), (221,0,0), (255,206,0)]), # German (Germany)
    ('h', [(255,153,51), (255,255,255), (19,136,8)], {'color':(0,0,128), 'radius':3}), # Hindi (India)
    ('jp', []), # Japanese (Japan)
    ('br', []), # Portuguese (Brazil)
    ('kr', []), # Korean (Korea)
    ('h', [(0,115,47), (255,255,255), (0,0,0)]), # Arabic (UAE)
]

for i, lang in enumerate(LANGUAGES):
    fname = os.path.join('/home/ubuntu/myos/initrd', f'flag_{i}.bmp')
    if i < len(flags_conf):
        conf = flags_conf[i]
        kind = conf[0]
        colors = conf[1]
        circle = conf[2] if len(conf) > 2 else None
        create_flag(fname, colors, stripes=kind, circle=circle)
    else:
        color = ((i * 37) % 255, (i * 91) % 255, (i * 157) % 255)
        create_flag(fname, [color], stripes='solid')

print("Generated {} flags successfully.".format(len(LANGUAGES)))

# Generate langs.h
with open('/home/ubuntu/myos/src/langs.h', 'w') as f:
    f.write("#ifndef LANGS_H\n")
    f.write("#define LANGS_H\n\n")
    f.write("typedef struct {\n")
    f.write("    const char* primary;\n")
    f.write("    const char* secondary;\n")
    f.write("} lang_def_t;\n\n")
    f.write(f"#define NUM_LANGS {len(LANGUAGES)}\n\n")
    f.write(f"static const lang_def_t LANGS[NUM_LANGS] = {{\n")
    for i, lang in enumerate(LANGUAGES):
        f.write(f'    {{"{lang[0]}", "{lang[1]}"}}')
        if i < len(LANGUAGES) - 1:
            f.write(",\n")
        else:
            f.write("\n")
    f.write("};\n\n")
    f.write("#endif\n")

print("Generated src/langs.h successfully.")
