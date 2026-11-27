import pytest
from PIL import Image
from agendaprint.raster import prepare_image, rows, render_text, diagnostic_receipt

def test_black_is_one_lsb_leftmost():
    image = Image.new('1', (384, 1), 1)
    for x in (0, 7, 8, 383): image.putpixel((x,0), 0)
    row = list(rows(image))[0]
    assert len(row) == 48
    assert row[0] == 0x81 and row[1] == 1 and row[-1] == 0x80
    assert sum(row[2:-1]) == 0

def test_alpha_is_white_and_aspect_ratio_preserved():
    image = prepare_image(Image.new('RGBA', (768, 100), (0,0,0,0)))
    assert image.size == (384, 50)
    assert not any(b for row in rows(image) for b in row)

def test_threshold_and_dither():
    for dither in (True, False):
        assert prepare_image(Image.new('L',(384,4),0), dither=dither).getextrema() == (0,0)

def test_text_wraps_long_words_and_unicode():
    image = render_text('Agenda è già pronta\n'+'W'*200)
    assert image.width == 384 and image.height > 100
    assert any(b for row in rows(image) for b in row)
    assert diagnostic_receipt().width == 384

def test_limits_and_empty_inputs():
    with pytest.raises(ValueError): render_text('  ')
    with pytest.raises(ValueError): render_text('x'*100001)
    with pytest.raises(ValueError): prepare_image(Image.new('1',(1,10000)))
    with pytest.raises(ValueError): list(rows(Image.new('1',(8,1))))
