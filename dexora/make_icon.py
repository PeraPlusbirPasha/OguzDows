from PIL import Image, ImageDraw
im = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
d.rounded_rectangle((0, 0, 255, 255), radius=52, fill=(16, 18, 79, 255))
for y in (54, 66, 78, 90, 166, 178, 190, 202):
    d.rectangle((62, y, 80, y + 6), fill=(13, 110, 253, 255))
d.polygon([(88, 54), (120, 86), (120, 170), (88, 202)], fill=(0, 180, 255, 255))
for y in (54, 66, 78, 90):
    d.rectangle((96, y, 156, y + 6), fill=(0, 200, 255, 255))
d.polygon([(164, 54), (196, 90), (196, 166), (164, 166)], fill=(0, 229, 255, 255))
for i, y in enumerate((166, 178, 190, 202)):
    d.rectangle((124, y, 196 - i * 10, y + 6), fill=(0, 180, 255, 255))
im.save("dexora/dexora.ico", sizes=[(256, 256), (128, 128), (64, 64), (32, 32), (16, 16)])
