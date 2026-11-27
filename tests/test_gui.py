import time
import tkinter as tk
import pytest
from agendaprint.gui import App

@pytest.fixture(scope='module')
def app():
    root=tk.Tk(); root.withdraw()
    application=App(root)
    yield application
    application.worker.submit(application.worker.driver.disconnect()).result(timeout=10)
    application.worker.stop(); application.worker.thread.join(timeout=10)
    root.destroy()

def test_preview_shows_white_paper(app):
    assert app.root.tk.call(str(app.photo),'get',100,0) == (255,255,255)
    assert app.image.mode == '1'

def test_clear_console(app):
    app._console('test entry')
    app.clear_console()
    assert app.console.get('1.0','end-1c') == ''
    assert app.console.cget('state') == 'disabled'

def test_background_render_updates_preview_and_leaves_tk_responsive(app):
    original=app.image
    app.preview_text()
    end=time.monotonic()+5
    while app.busy and time.monotonic()<end:
        app.root.update()
        time.sleep(.01)
    assert not app.busy
    assert app.image is not original and app.image.width == 384
