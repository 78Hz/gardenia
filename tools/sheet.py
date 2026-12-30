"""The scripted test's screenshots on one sheet: python3 tools/sheet.py build/host OUT.png"""
import sys
from PIL import Image
N = "home home_morph osc1 osc2 mixer filter env lfo matrix2 program fx arp seq setup tuning write".split()
W = Image.new("RGB", (1010, 1010), (60, 60, 60))
for i, x in enumerate(N):
    W.paste(Image.open(f"{sys.argv[1]}/{x}.png").convert("RGB").resize((240, 240)), (10 + i % 4 * 250, 10 + i // 4 * 250))
W.save(sys.argv[2])
