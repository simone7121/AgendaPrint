"""Interactive local provisioning: secrets are entered by the user, never via chat."""
from pathlib import Path
import queue
import threading
import tkinter as tk
from tkinter import ttk,filedialog
from . import device_setup as setup

def launch():
    root=tk.Tk();root.title('Configura AgendaPrint ESP32-C6');root.geometry('700x420')
    root.minsize(650,400);frame=ttk.Frame(root,padding=24);frame.pack(fill='both',expand=True)
    ttk.Label(frame,text='Collega il tuo calendario ad AgendaPrint',font=('Segoe UI',18)).grid(row=0,column=0,columnspan=3,sticky='w',pady=(0,16))
    choices=list((setup.WORKSPACE/'secrets').glob('*.json'))
    client=tk.StringVar(value=str(choices[0]) if len(choices)==1 else '')
    port=tk.StringVar(value='COM4');ssid=tk.StringVar();password=tk.StringVar();status=tk.StringVar(value='Inserisci la rete Wi-Fi 2.4 GHz. Il consenso Google si aprirà nel browser.')
    entries=[]
    for row,(label,variable,secret) in enumerate([('Porta USB',port,False),('Client OAuth JSON',client,False),('Nome rete Wi-Fi',ssid,False),('Password Wi-Fi',password,True)],1):
        ttk.Label(frame,text=label).grid(row=row,column=0,sticky='w',pady=7)
        entry=ttk.Entry(frame,textvariable=variable,show='•' if secret else '',width=48)
        entry.grid(row=row,column=1,sticky='ew',padx=12);entries.append(entry)
    def browse():
        path=filedialog.askopenfilename(parent=root,title='Client OAuth App desktop',filetypes=[('JSON','*.json')])
        if path:client.set(path)
    browse_button=ttk.Button(frame,text='Sfoglia…',command=browse);browse_button.grid(row=2,column=2)
    ttk.Label(frame,text='Calendario principale “Eventi” · sola lettura · stampa giornaliera alle 07:00\nNessuna password o token viene salvato sul PC.',wraplength=620).grid(row=5,column=0,columnspan=3,sticky='w',pady=18)
    ttk.Label(frame,textvariable=status,wraplength=620).grid(row=7,column=0,columnspan=3,sticky='w',pady=12)
    events=queue.Queue();running=False
    def work(path,network,key,device):
        serial=None
        try:
            config=setup.load_client_config(path)
            # Validate Wi-Fi lengths before asking for Google consent.
            setup.make_configuration(wifi_ssid=network,wifi_password=key,oauth_client_id='check',oauth_client_secret='check',refresh_token='check')
            serial=setup.open_serial(device)
            probe=setup.exchange(serial,{'cmd':'status'})
            serial.close();serial=None
            if probe.get('busy'):raise setup.SetupError('Il dispositivo è occupato. Attendi e riprova.')
            events.put(('status','Autorizza AgendaPrint nel browser. Questa finestra rimane in attesa.'))
            token=setup.authorize(config);desktop=config['installed']
            payload=setup.make_configuration(wifi_ssid=network,wifi_password=key,oauth_client_id=desktop['client_id'],oauth_client_secret=desktop['client_secret'],refresh_token=token)
            serial=setup.open_serial(device);setup.exchange(serial,payload)
            events.put(('done','Configurazione salvata sull’ESP32. Si sta riavviando: attendi qualche secondo, poi controlla lo stato.'))
        except setup.SetupError as exc:events.put(('error',str(exc)))
        except Exception:events.put(('error','Configurazione non completata. Controlla USB, client OAuth e consenso Google; nessun dettaglio sensibile mostrato.'))
        finally:
            if serial is not None:serial.close()
    def start():
        nonlocal running
        if running:return
        running=True;start_button.configure(state='disabled');browse_button.configure(state='disabled')
        for entry in entries:entry.configure(state='disabled')
        status.set('Controllo USB e avvio autorizzazione Google…')
        threading.Thread(target=work,args=(client.get(),ssid.get(),password.get(),port.get()),daemon=True).start()
    start_button=ttk.Button(frame,text='Autorizza Google e configura ESP32',command=start);start_button.grid(row=6,column=0,columnspan=3,sticky='w')
    def poll():
        nonlocal running
        try:
            while True:
                kind,text=events.get_nowait();status.set(text)
                if kind in ('done','error'):
                    running=False;start_button.configure(state='normal');browse_button.configure(state='normal')
                    for entry in entries:entry.configure(state='normal')
                    password.set('')
        except queue.Empty:pass
        root.after(100,poll)
    frame.columnconfigure(1,weight=1);root.after(100,poll)
    def close():
        if running:status.set('Attendi il completamento o annulla il consenso nel browser.');return
        root.destroy()
    root.protocol('WM_DELETE_WINDOW',close);root.mainloop()

if __name__=='__main__':launch()
