import re
with open("/home/ubuntu/myos/src/langs.h", "r", encoding="utf-8") as f:
    content = f.read()

chars = set()
for match in re.finditer(r'"([^"]*)"', content):
    s = match.group(1)
    for c in s:
        if ord(c) >= 0x20:
            chars.add(ord(c))

for c in range(0x20, 0x7F):
    chars.add(c)

ranges = [hex(c) for c in sorted(chars)]
print(",".join(ranges))
