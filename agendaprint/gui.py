"""Tk owns every widget; worker results cross a queue, never direct callbacks."""
import asyncio
from concurrent.futures import CancelledError
from datetime import datetime
import logging
from pathlib import Path
import queue
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from PIL import ImageTk
from .ble import BleWorker
from .config import DEFAULT_ADDRESS, Pacing
from .logging_setup import configure_logging
from .protocol import describe, feed, Frame
from .raster import render_text, load_image, diagnostic_receipt, rows

log = logging.getLogger('agendaprint')


class App:
    def __init__(self, root):
        self.root = root
        self.log_path = configure_logging()
        self.events = queue.Queue()
        self.worker = BleWorker(lambda *event: self.events.put(event))
        self.devices = []
        self.image = None
        self.photo = None
        self.connected = False
        self.busy = False
        self.closing = False
        self.operation_buttons = []
        self.connection_buttons = []
        self.status = tk.StringVar(value='Pronto • esegui una scansione o inserisci il MAC')
        self.connection = tk.StringVar(value='Disconnessa')
        self.firmware = tk.StringVar(value='Firmware: —')
        self.device_state = tk.StringVar(value='Stato grezzo: —')
        self.address = tk.StringVar(value=DEFAULT_ADDRESS)
        self.chunk = tk.StringVar(value='20')
        self.chunk_delay = tk.StringVar(value='5')
        self.row_delay = tk.StringVar(value='0')
        self.end_feed = tk.StringVar(value='96')
        self.font_size = tk.StringVar(value='22')
        self.feed_steps = tk.StringVar(value='48')
        self.dither = tk.BooleanVar(value=True)
        self.threshold = tk.StringVar(value='128')
        self.preview_info = tk.StringVar(value='384 pixel • nero = 1 • pixel sinistro = bit 0')
        self._build()
        self.set_preview(diagnostic_receipt())
        self._update_buttons()
        root.report_callback_exception = self._tk_error
        root.protocol('WM_DELETE_WINDOW', self.close)
        root.after(40, self._poll)

    def _build(self):
        r = self.root
        r.title('AgendaPrint • MX10 Diagnostic Tool v0.1')
        r.geometry('1200x860'); r.minsize(960, 700)
        r.configure(bg='#15191f')
        style = ttk.Style(r); style.theme_use('clam')
        style.configure('.', background='#20262f', foreground='#e5e9f0', font=('Segoe UI', 10))
        style.configure('TFrame', background='#15191f')
        style.configure('TLabelframe', background='#15191f', bordercolor='#394454')
        style.configure('TLabelframe.Label', background='#15191f', foreground='#aab9cd')
        style.configure('TLabel', background='#15191f')
        style.configure('Title.TLabel', font=('Segoe UI Semibold', 22), foreground='#ffffff')
        style.configure('TButton', padding=(10, 6), background='#303b4b')
        style.map('TButton', background=[('active','#435672'),('disabled','#242a33')],
                  foreground=[('disabled','#758092')])
        style.configure('TEntry', fieldbackground='#252e3b', foreground='#f3f4f6', insertcolor='white')
        style.configure('TCombobox', fieldbackground='#252e3b', foreground='#f3f4f6')
        style.map('TCombobox', fieldbackground=[('readonly','#252e3b')], foreground=[('readonly','#f3f4f6')])
        style.configure('TNotebook', background='#15191f')
        style.configure('TNotebook.Tab', padding=(16,8), background='#293241')
        style.map('TNotebook.Tab', background=[('selected','#435672')])
        style.configure('Horizontal.TProgressbar', background='#5cc7a4', troughcolor='#252e3b')
        r.option_add('*TCombobox*Listbox.background', '#252e3b')
        r.option_add('*TCombobox*Listbox.foreground', '#e5e9f0')
        main = ttk.Frame(r, padding=18); main.pack(fill='both', expand=True)
        heading = ttk.Frame(main); heading.pack(fill='x')
        ttk.Label(heading, text='AgendaPrint', style='Title.TLabel').pack(side='left')
        ttk.Label(heading, text='MX10 / diagnostica BLE  •  v0.1').pack(side='left', padx=20)
        ttk.Label(heading, textvariable=self.connection, foreground='#5cc7a4').pack(side='right')
        device = ttk.LabelFrame(main, text='Connessione', padding=10); device.pack(fill='x', pady=(14,10))
        self.device_combo = ttk.Combobox(device, state='readonly', width=33)
        self.device_combo.grid(row=0,column=0,sticky='ew',padx=(0,8))
        self.device_combo.bind('<<ComboboxSelected>>', self.select_device)
        self._button(device,'Scansiona',self.scan,row=0,column=1)
        ttk.Entry(device,textvariable=self.address,width=21).grid(row=0,column=2,padx=8)
        self._button(device,'Connetti / riconnetti',self.connect,row=0,column=3)
        self.disconnect_button = self._button(device,'Disconnetti',self.disconnect,row=0,column=4,connected=True)
        ttk.Label(device,textvariable=self.firmware).grid(row=1,column=0,columnspan=2,sticky='w',pady=(10,0))
        ttk.Label(device,textvariable=self.device_state).grid(row=1,column=2,columnspan=3,sticky='w',pady=(10,0))
        device.columnconfigure(0,weight=1)
        controls = ttk.Frame(main); controls.pack(fill='x',pady=(0,10))
        self._button(controls,'Leggi firmware',lambda:self.query(0xA8),row=0,column=0,connected=True)
        self._button(controls,'Leggi stato',lambda:self.query(0xA3),row=0,column=1,connected=True)
        ttk.Label(controls,text='Passi carta').grid(row=0,column=2,padx=(16,4))
        ttk.Entry(controls,textvariable=self.feed_steps,width=7).grid(row=0,column=3)
        self._button(controls,'Avanza carta',self.feed_paper,row=0,column=4,connected=True)
        self._button(controls,'Scontrino diagnostico',lambda:self.set_preview(diagnostic_receipt()),row=0,column=5)
        body = ttk.Panedwindow(main,orient='horizontal'); body.pack(fill='both',expand=True)
        left = ttk.Frame(body); right = ttk.LabelFrame(body,text='Anteprima raster • 384 px',padding=8)
        body.add(left,weight=3); body.add(right,weight=2)
        tabs = ttk.Notebook(left); tabs.pack(fill='both',expand=True,padx=(0,12))
        text_tab = ttk.Frame(tabs,padding=10); tabs.add(text_tab,text='Testo')
        self.text = self._text(text_tab,height=12); self.text.pack(fill='both',expand=True)
        self.text.insert('1.0','La mia agenda\n\n09:00  Primo impegno\n11:30  Pausa caffè\n\nAgendaPrint / MX10')
        text_controls = ttk.Frame(text_tab); text_controls.pack(fill='x',pady=(10,0))
        ttk.Label(text_controls,text='Font px').pack(side='left')
        ttk.Entry(text_controls,textvariable=self.font_size,width=5).pack(side='left',padx=6)
        b=ttk.Button(text_controls,text='Anteprima testo',command=self.preview_text); b.pack(side='right')
        self.operation_buttons.append(b)
        image_tab = ttk.Frame(tabs,padding=12); tabs.add(image_tab,text='Immagine')
        ttk.Label(image_tab,text='PNG, JPEG, BMP, TIFF, GIF (primo frame)\nProporzioni conservate; trasparenza su bianco.\nMassimo 4096 righe dopo il ridimensionamento.',justify='left').pack(anchor='w',pady=10)
        ttk.Checkbutton(image_tab,text='Dithering Floyd–Steinberg',variable=self.dither).pack(anchor='w',pady=8)
        threshold_row=ttk.Frame(image_tab); threshold_row.pack(fill='x')
        ttk.Label(threshold_row,text='Soglia senza dithering (0..255)').pack(side='left')
        ttk.Entry(threshold_row,textvariable=self.threshold,width=6).pack(side='left',padx=8)
        b=ttk.Button(image_tab,text='Apri immagine…',command=self.preview_image); b.pack(anchor='w',pady=15)
        self.operation_buttons.append(b)
        raw_tab=ttk.Frame(tabs,padding=10); tabs.add(raw_tab,text='Comandi HEX')
        ttk.Label(raw_tab,text='Invio manuale esplicito su AE01.\nInserire un frame completo (header, payload, CRC, FF).\nI frame Cat sono validati prima dell’invio.',justify='left').pack(anchor='w',pady=(0,10))
        self.hex_input=self._text(raw_tab,height=6); self.hex_input.pack(fill='x')
        self.hex_input.insert('1.0','51 78 A3 00 01 00 00 00 FF')
        b=ttk.Button(raw_tab,text='Invia HEX',command=self.send_hex); b.pack(anchor='e',pady=10)
        self.operation_buttons.append(b); self.connection_buttons.append(b)
        ttk.Label(raw_tab,text='Nessuna configurazione termica viene inviata automaticamente.',wraplength=430).pack(anchor='w')
        pacing_tab=ttk.Frame(tabs,padding=12); tabs.add(pacing_tab,text='Pacing BLE')
        for index,(label,var) in enumerate([('Byte per chunk (1..512)',self.chunk),('Pausa tra chunk (ms)',self.chunk_delay),('Pausa tra righe (ms)',self.row_delay),('Carta extra a fine stampa (passi)',self.end_feed)]):
            ttk.Label(pacing_tab,text=label).grid(row=index,column=0,sticky='w',pady=8)
            ttk.Entry(pacing_tab,textvariable=var,width=10).grid(row=index,column=1,padx=12)
        ttk.Label(pacing_tab,text='Default rapido: 20 byte / 5 ms / 0 ms.\nCarta extra: 96 passi (0 disabilita).\nSe perdi righe: prova 20 ms tra chunk e 40 ms tra righe.\nIl chunk è limitato anche dalla caratteristica BLE.\nLe modifiche valgono dall’operazione successiva.',justify='left',wraplength=440).grid(row=4,column=0,columnspan=2,sticky='w',pady=16)
        preview_area=ttk.Frame(right); preview_area.pack(fill='both',expand=True)
        self.canvas=tk.Canvas(preview_area,bg='#343d49',highlightthickness=0,width=400,height=300)
        scroll=ttk.Scrollbar(preview_area,orient='vertical',command=self.canvas.yview)
        self.canvas.configure(yscrollcommand=scroll.set)
        scroll.pack(side='right',fill='y'); self.canvas.pack(fill='both',expand=True)
        self.canvas.bind('<MouseWheel>',lambda e:self.canvas.yview_scroll(-int(e.delta/120),'units'))
        ttk.Label(right,textvariable=self.preview_info,wraplength=390).pack(anchor='w',pady=6)
        print_controls=ttk.Frame(right); print_controls.pack(fill='x')
        self.print_button=ttk.Button(print_controls,text='Stampa anteprima',command=self.print_preview)
        self.print_button.pack(side='left'); self.operation_buttons.append(self.print_button); self.connection_buttons.append(self.print_button)
        self.cancel_button=ttk.Button(print_controls,text='Interrompi invio',command=self.cancel_print)
        self.cancel_button.pack(side='right')
        self.progress=ttk.Progressbar(main,mode='determinate'); self.progress.pack(fill='x',pady=(12,4))
        ttk.Label(main,textvariable=self.status,wraplength=1120).pack(anchor='w')
        console_box=ttk.LabelFrame(main,text='Console TX / RX • timestamp locale',padding=8)
        console_box.pack(fill='both',pady=(10,0))
        console_top=ttk.Frame(console_box); console_top.pack(fill='x')
        ttk.Label(console_top,text='Ultime 2000 righe a schermo • log ruotati su disco').pack(side='left')
        ttk.Button(console_top,text='Esporta log…',command=self.export_logs).pack(side='right')
        ttk.Button(console_top,text='Pulisci console',command=self.clear_console).pack(side='right',padx=8)
        self.console=self._text(console_box,height=7); self.console.pack(fill='both',expand=True,pady=(6,0))
        self.console.configure(state='disabled')

    def _text(self,parent,**kwargs):
        return tk.Text(parent,bg='#10151c',fg='#d8e3ef',insertbackground='white',
                       selectbackground='#435672',font=('Consolas',10),relief='flat',padx=10,pady=8,wrap='word',**kwargs)

    def _button(self,parent,label,callback,*,row,column,connected=False):
        button=ttk.Button(parent,text=label,command=callback)
        button.grid(row=row,column=column,padx=3,sticky='w')
        self.operation_buttons.append(button)
        if connected: self.connection_buttons.append(button)
        return button

    def _update_buttons(self):
        for button in self.operation_buttons:
            enabled=not self.busy and not self.closing and (self.connected or button not in self.connection_buttons)
            button.configure(state='normal' if enabled else 'disabled')
        self.cancel_button.configure(state='normal' if self.busy and not self.closing else 'disabled')

    def _pacing(self):
        return Pacing(int(self.chunk.get()),float(self.chunk_delay.get()),float(self.row_delay.get()),int(self.end_feed.get()))

    def _error(self,exc):
        text=str(exc) or type(exc).__name__
        log.error('%s: %s',type(exc).__name__,text)
        self.status.set('Errore: '+text); self._console('ERRORE '+text)
        if not self.closing: messagebox.showerror('AgendaPrint',text,parent=self.root)

    def _tk_error(self,kind,value,traceback):
        log.error('GUI error',exc_info=(kind,value,traceback)); self._error(value)

    def _submit(self,label,coroutine,on_result=None):
        if self.busy or self.closing:
            coroutine.close(); return
        self.busy=True; self.status.set(label+'…'); self._update_buttons()
        future=self.worker.submit(coroutine)
        future.add_done_callback(lambda f:self.events.put(('done',(label,f,on_result))))

    def _poll(self):
        for _ in range(200):
            try: kind,value=self.events.get_nowait()
            except queue.Empty: break
            if kind=='hex':
                direction,raw=value; self._console(direction+' '+raw.hex(' ').upper())
            elif kind=='message': self._console(value)
            elif kind=='connection':
                self.connected=value; self.connection.set('Connessa • AE01 / AE02' if value else 'Disconnessa')
                if not value:
                    self.firmware.set('Firmware: —'); self.device_state.set('Stato grezzo: —')
                self._update_buttons()
            elif kind=='frame':
                self._console(describe(value))
                if value.direction==1 and value.opcode==0xA8: self.firmware.set(describe(value))
                if value.direction==1 and value.opcode==0xA3: self.device_state.set(describe(value))
            elif kind=='progress':
                current,total=value; self.progress.configure(value=100*current/total)
                self.status.set(f'Righe inviate: {current}/{total} • uscita su carta da verificare')
            elif kind=='devices':
                self.devices=value
                self.device_combo.configure(values=[f'{d.name or "Senza nome"} | {d.address} | {a.rssi} dBm' for d,a in value])
                self._console(f'Scansione: {len(value)} dispositivi')
                preferred=next((i for i,(d,a) in enumerate(value) if d.address.upper()==DEFAULT_ADDRESS),None)
                if preferred is not None:
                    self.device_combo.current(preferred); self.select_device()
            elif kind=='done':
                label,future,callback=value
                self.busy=False; self._update_buttons()
                try:
                    result=future.result()
                    if callback is not None and not self.closing: callback(result)
                    if not self.closing:
                        self.status.set('Invio raster completato • stampa fisica da verificare' if label=='Stampa' else label+' completato')
                except CancelledError:
                    self.status.set('Invio interrotto • i dati già inviati possono ancora essere stampati')
                except Exception as exc: self._error(exc)
        if not self.closing: self.root.after(40,self._poll)

    def _console(self,message):
        stamp=datetime.now().astimezone().isoformat(timespec='milliseconds')
        self.console.configure(state='normal')
        self.console.insert('end',f'{stamp}  {message}\n')
        line_count=int(self.console.index('end-1c').split('.')[0])
        if line_count>2000: self.console.delete('1.0',f'{line_count-2000}.0')
        self.console.see('end'); self.console.configure(state='disabled')

    def clear_console(self):
        self.console.configure(state='normal')
        self.console.delete('1.0','end')
        self.console.configure(state='disabled')

    def select_device(self,event=None):
        index=self.device_combo.current()
        if 0<=index<len(self.devices): self.address.set(self.devices[index][0].address)

    def scan(self): self._submit('Scansione BLE',self.worker.driver.scan())

    def connect(self):
        address=self.address.get().strip()
        if not address: raise ValueError('Inserire un indirizzo BLE')
        target=next((d for d,a in self.devices if d.address.upper()==address.upper()),address)
        async def reconnect():
            if self.worker.driver.connected: await self.worker.driver.disconnect()
            await self.worker.driver.connect(target)
        self._submit('Connessione',reconnect())

    def disconnect(self): self._submit('Disconnessione',self.worker.driver.disconnect())

    def query(self,opcode): self._submit('Lettura dispositivo',self.worker.driver.query(opcode,self._pacing()))

    def feed_paper(self):
        raw=feed(int(self.feed_steps.get()))
        self._submit('Avanzamento carta',self.worker.driver.send(raw,self._pacing()))

    def preview_text(self):
        text=self.text.get('1.0','end-1c'); size=int(self.font_size.get())
        self._submit('Rendering testo',asyncio.to_thread(render_text,text,size),self.set_preview)

    def preview_image(self):
        path=filedialog.askopenfilename(parent=self.root,title='Apri immagine',filetypes=[('Immagini','*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff'),('Tutti i file','*.*')])
        if path:
            dither=self.dither.get(); threshold=int(self.threshold.get())
            self._submit('Importazione immagine',asyncio.to_thread(load_image,path,dither=dither,threshold=threshold),self.set_preview)

    def set_preview(self,image):
        self.image=image
        # Mode 1 may contain white=1; ImageTk maps it to RGB(1,1,1).
        # Explicit RGB conversion normalizes white to 255 for display only.
        self.photo=ImageTk.PhotoImage(image.convert('RGB'),master=self.root)
        self.canvas.delete('all'); self.canvas.create_image(8,8,image=self.photo,anchor='nw')
        self.canvas.configure(scrollregion=(0,0,400,image.height+16))
        self.canvas.yview_moveto(0)
        self.preview_info.set(f'384 × {image.height} px • {image.height*48:,} byte raster\nNero = 1 • pixel sinistro = bit 0')
        self.progress.configure(value=0)

    def print_preview(self):
        if self.image is None: raise ValueError('Preparare prima un’anteprima')
        pacing=self._pacing(); image=self.image.copy()
        async def job():
            await self.worker.driver.print_rows(rows(image),pacing)
        self.progress.configure(value=0)
        self._submit('Stampa',job())

    def cancel_print(self):
        self.worker.driver.cancel_print()
        self.status.set('Interruzione richiesta • attendo la fine del frame in corso')

    def send_hex(self):
        raw=bytes.fromhex(self.hex_input.get('1.0','end-1c'))
        Frame.decode(raw)
        self._submit('Invio HEX',self.worker.driver.send(raw,self._pacing()))

    def export_logs(self):
        path=filedialog.asksaveasfilename(parent=self.root,title='Esporta log',defaultextension='.log',initialfile='agendaprint-export.log')
        if not path: return
        for handler in log.handlers: handler.flush()
        sources=[Path(str(self.log_path)+f'.{i}') for i in (3,2,1)]+[self.log_path]
        if Path(path).resolve() in [p.resolve() for p in sources]:
            raise ValueError('Scegliere una destinazione diversa dai log attivi')
        with open(path,'w',encoding='utf-8') as output:
            for source in sources:
                if source.exists(): output.write(source.read_text(encoding='utf-8'))
        self.status.set('Log esportati: '+path)

    def close(self):
        if self.closing: return
        self.closing=True; self.status.set('Chiusura connessione BLE…'); self._update_buttons()
        self.worker.driver.cancel_print()
        future=self.worker.submit(self.worker.driver.disconnect())
        deadline=self.root.after(15000,self._finish_close)
        def check():
            if future.done():
                self.root.after_cancel(deadline)
                try: future.result()
                except Exception: log.exception('Disconnect on close failed')
                self._finish_close()
            else: self.root.after(50,check)
        self.root.after(50,check)

    def _finish_close(self):
        self.worker.stop(); self.root.destroy()


def launch(*, smoke_test=False):
    root=tk.Tk(); app=App(root)
    if smoke_test:
        def smoke():
            assert app.image.width==384
            app.preview_text()
            def check():
                if app.busy: root.after(50,check); return
                assert app.image.width==384
                app.close()
            root.after(100,check)
        root.after(100,smoke)
    root.mainloop()
    app.worker.thread.join(timeout=10)
    if app.worker.thread.is_alive(): log.warning('BLE worker still shutting down')
