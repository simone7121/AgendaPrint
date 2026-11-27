"""Show local device access without writing the admin password to files or chat."""
import ipaddress
import queue
import threading
import tkinter as tk
from tkinter import ttk
import webbrowser
from .device_setup import open_serial,exchange

def launch(port="COM4"):
    root=tk.Tk();root.title('Apri AgendaPrint');root.geometry('610x330');root.minsize(560,300)
    box=ttk.Frame(root,padding=24);box.pack(fill='both',expand=True)
    ttk.Label(box,text='AgendaPrint · pannello del dispositivo',font=('Segoe UI',17)).pack(anchor='w',pady=(0,14))
    state=tk.StringVar(value='Lettura accesso locale da COM4…');url=tk.StringVar();password=tk.StringVar()
    ttk.Label(box,textvariable=state,wraplength=550).pack(anchor='w',pady=6)
    ttk.Entry(box,textvariable=url,state='readonly').pack(fill='x',pady=6)
    ttk.Label(box,text='Utente: admin').pack(anchor='w',pady=6)
    entry=ttk.Entry(box,textvariable=password,show='•',state='readonly');entry.pack(fill='x',pady=6)
    buttons=ttk.Frame(box);buttons.pack(fill='x',pady=10)
    def copy():root.clipboard_clear();root.clipboard_append(password.get());state.set('Password copiata. Incollala nella richiesta di accesso del browser.')
    copy_button=ttk.Button(buttons,text='Copia password',command=copy,state='disabled');copy_button.pack(side='left')
    open_button=ttk.Button(buttons,text='Apri dashboard',command=lambda:webbrowser.open(url.get()),state='disabled');open_button.pack(side='right')
    events=queue.Queue()
    def read():
        serial=None
        try:
            serial=open_serial(port);access=exchange(serial,{'cmd':'web_access'})
            address=access.get('ip','')
            if not address:raise ValueError('offline')
            ipaddress.ip_address(address)
            if access.get('user')!='admin' or not isinstance(access.get('password'),str):raise ValueError('invalid')
            events.put((address,access['password']))
        except Exception:events.put(None)
        finally:
            if serial is not None:serial.close()
    def poll():
        try:access=events.get_nowait()
        except queue.Empty:root.after(100,poll);return
        if not access:state.set('Dispositivo non raggiungibile via USB. Controlla la porta USB e il Wi-Fi, poi riapri questa finestra.');return
        url.set('http://'+access[0]+'/');password.set(access[1]);state.set('Copia la password, poi apri la dashboard e accedi come admin. Indirizzo alternativo: http://agendaprint.local/')
        copy_button.configure(state='normal');open_button.configure(state='normal')
    threading.Thread(target=read,daemon=True).start();root.after(100,poll);root.mainloop()

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description='Accesso alla dashboard AgendaPrint via USB')
    parser.add_argument('--port',default='COM4',help='Porta USB della scheda (default: COM4)')
    launch(parser.parse_args().port)
