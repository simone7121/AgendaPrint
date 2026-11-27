"""384-dot images; Pillow white=1 is converted explicitly to printer black=1."""
from datetime import datetime
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageOps

WIDTH = 384
MAX_HEIGHT = 4096


def prepare_image(source: Image.Image, *, dither: bool = True, threshold: int = 128) -> Image.Image:
    if not 0 <= threshold <= 255:
        raise ValueError('Soglia: 0..255')
    source = ImageOps.exif_transpose(source)
    height = max(1, round(source.height * WIDTH / source.width))
    if height > MAX_HEIGHT:
        raise ValueError(f'Raster troppo alto (massimo {MAX_HEIGHT} righe)')
    rgba = source.convert('RGBA')
    background = Image.new('RGBA', rgba.size, 'white')
    background.alpha_composite(rgba)
    gray = background.convert('L').resize((WIDTH, height), Image.Resampling.LANCZOS)
    if dither:
        return gray.convert('1', dither=Image.Dither.FLOYDSTEINBERG)
    return gray.point(lambda x: 255 if x >= threshold else 0, mode='1')


def load_image(path: str, **options) -> Image.Image:
    with Image.open(path) as source:
        return prepare_image(source, **options)


def rows(image: Image.Image):
    if image.width != WIDTH or image.mode != '1' or not 0 < image.height <= MAX_HEIGHT:
        raise ValueError('Richiesto raster monocromatico 384 pixel, altezza 1..4096')
    pixels = image.load()
    for y in range(image.height):
        row = bytearray(48)
        for x in range(WIDTH):
            if pixels[x, y] == 0:
                row[x // 8] |= 1 << (x % 8)
        yield bytes(row)


def _font(size: int):
    for name in ('C:/Windows/Fonts/consola.ttf', 'DejaVuSansMono.ttf'):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default(size=size)


def render_text(text: str, size: int = 22) -> Image.Image:
    if not text.strip() or len(text) > 100000:
        raise ValueError('Inserire testo (massimo 100000 caratteri)')
    if not 10 <= size <= 64:
        raise ValueError('Dimensione carattere: 10..64')
    font = _font(size)
    line_height = size + 8
    lines = []
    for paragraph in text.expandtabs(4).split('\n'):
        current = ''
        for char in paragraph:
            if font.getlength(current + char) > WIDTH - 24 and current:
                lines.append(current); current = ''
                if (len(lines) + 1) * line_height + 24 > MAX_HEIGHT:
                    raise ValueError('Testo troppo lungo per una stampa')
            current += char
        lines.append(current)
        if len(lines) * line_height + 24 > MAX_HEIGHT:
            raise ValueError('Testo troppo lungo per una stampa')
    image = Image.new('1', (WIDTH, len(lines) * line_height + 24), 1)
    draw = ImageDraw.Draw(image)
    for index, line in enumerate(lines):
        draw.text((12, 12 + index * line_height), line, font=font, fill=0)
    return image


def diagnostic_receipt() -> Image.Image:
    image = render_text('AgendaPrint v0.1\nMX10 / Cat 5178\n' + datetime.now().astimezone().strftime('%Y-%m-%d %H:%M:%S %Z')
                        + '\n384 px - 48 byte/riga\nSinistra > destra\n0123456789\nè à ò ù ì\nCRC verificato\nProva hardware da osservare\n\n')
    draw = ImageDraw.Draw(image)
    y = image.height - 40
    draw.line((0, y, 383, y), fill=0)
    draw.rectangle((0, y+4, 7, y+24), fill=0)
    draw.rectangle((368, y+4, 383, y+12), fill=0)
    for x in range(32, 350, 8):
        draw.line((x, y+8, x, y+20), fill=0)
    return image
