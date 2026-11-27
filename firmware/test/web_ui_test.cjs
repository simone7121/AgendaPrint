// Simulated browser DOM/API tests. No device, Google API or network access.
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');
class Element {
  constructor(tag='div') { this.tagName=tag; this.children=[]; this.dataset={}; this.attributes={}; this.value=''; this.checked=false; this.disabled=false; this.hidden=false; this.textContent=''; this.classList={toggle(){}}; }
  append(...children) { this.children.push(...children); }
  replaceChildren(...children) { this.children=children; }
  setAttribute(key,value) { this.attributes[key]=value; }
  addEventListener() {}
}
const elements = new Map();
const document = {
  getElementById(id) { if (!elements.has(id)) elements.set(id,new Element()); return elements.get(id); },
  createElement(tag) { return new Element(tag); },
  createTextNode(text) { return {textContent:text}; },
  querySelectorAll(selector) {
    if (selector.startsWith('#weekdays input')) return document.getElementById('weekdays').children.map(label=>label.children[0]).filter(input=>!selector.includes(':checked')||input.checked);
    if (selector==='[data-print-event]') return document.getElementById('events').children.flatMap(li=>li.children.filter(child=>child.dataset?.printEvent));
    return [];
  },
};
const source=fs.readFileSync(path.join(__dirname,'../src/web_page.h'),'utf8');
const script=source.match(/<script>([\s\S]*?)<\/script>/)[1];
// Parse the complete shipped script, then evaluate without its network startup.
new vm.Script(script);
let calls=[], reply={ok:true,status:200,text:async()=>JSON.stringify({})};
const context=vm.createContext({document,console,Date,JSON,Number,String,Array,Math,Error,setTimeout:()=>1,clearTimeout(){},setInterval(){},fetch:async(...args)=>{calls.push(args);return reply;}});
vm.runInContext(script.replace('drawCalendar();poll();setInterval(poll,3000);',''),context);
const run=code=>vm.runInContext(code,context);
(async()=>{
  assert.equal(run("iso(parse('2026-03-29'))"),'2026-03-29','local DST date must not shift');
  run("selected='2026-11-27';month=parse(selected);drawCalendar()");
  assert.equal(elements.get('monthGrid').children.length,49,'November 2026 has 7 headers and 42 dates');
  assert.equal(elements.get('monthGrid').children[7].attributes['aria-label'].includes('lunedì'),true);
  run("state={selected_date:'2026-11-26',events:[{id:'old',title:'STALE'}]};renderEvents()");
  assert.equal(elements.get('events').children.length,1);
  assert.equal(elements.get('printDay').disabled,true,'stale date cannot print');
  run("state={busy:true,selected_date:selected,events:[{id:'one',title:'<script>alert(1)</script>',time:'09:00'},{title:'Missing ID'}]};renderEvents()");
  assert.equal(elements.get('printDay').disabled,false,'queue accepts manual requests while printer busy');
  assert.equal(elements.get('events').children[0].children[0].children[0].textContent,'<script>alert(1)</script>','title is plain text');
  assert.equal(document.querySelectorAll('[data-print-event]')[1].disabled,true,'missing event ID cannot print');
  assert.equal(elements.get('events').children[0].children[0].children.length,2,'missing optional details do not add blank rows');
  run("state.events[0].time='09:00 - 10:30';state.events[0].location='Via Roma';state.events[0].description='<img src=x>\\nDocumenti';renderEvents()");
  const detailNodes=elements.get('events').children[0].children[0].children;
  assert.equal(detailNodes[1].textContent,'09:00 - 10:30');
  assert.equal(detailNodes[2].textContent,'📍 Via Roma');
  assert.equal(detailNodes[3].textContent,'<img src=x>\nDocumenti','description stays plain text');
  const first=elements.get('events').children[0];run('renderEvents()');
  assert.equal(elements.get('events').children[0],first,'unchanged status preserves focusable event nodes');
  await run("api('/api/job',{job:'print',date:selected,event_id:'one'})");
  assert.equal(calls[0][1].headers['X-AgendaPrint'],'1');
  assert.equal(calls[0][1].headers['Content-Type'],'application/json');
  assert.equal(JSON.parse(calls[0][1].body).event_id,'one');
  reply={ok:false,status:409,text:async()=>JSON.stringify({error:'Coda piena'})};
  await assert.rejects(run("api('/api/job',{})"),/Coda piena/);
  reply={ok:false,status:503,text:async()=>'Stampante non disponibile'};
  await assert.rejects(run("api('/api/job',{})"),/Stampante non disponibile/);
  run("calendarPending=true;calendarSerial=1;selected='2026-11-28';state={selected_date:'2026-11-27',events:[]};renderEvents()");
  assert.equal(elements.get('printDay').disabled,true);
  const before=run('selected');run("selectDay('2100-01-01')");assert.equal(run('selected'),before);
  assert.equal(run("document.querySelectorAll('#weekdays input').reduce((mask,input)=>mask|Number(input.value),0)"),127);
  calls=[];
  let acknowledge;
  context.fetch=async(url,options)=>{calls.push([url,options]);if(url==='/api/job')await new Promise(resolve=>{acknowledge=resolve;});return {ok:true,status:200,text:async()=>url==='/api/status'?JSON.stringify({selected_date:'2026-11-28',today:'2026-11-28',events:[],settings:{},network:{}}):'{}'};};
  run("calendarPending=false;formsLoaded=true;state={selected_date:selected,events:[]}");
  const pending=run("printJob($('printDay'),'one')");
  await run("printJob($('printDay'),'one')");
  assert.equal(calls.filter(call=>call[0]==='/api/job').length,1,'double click queues only one job before acknowledgement');
  acknowledge();await pending;
  calls=[];
  run("selectDay('2026-11-29');selectDay('2026-11-30')");
  await run('requestCalendar()');
  assert.equal(JSON.parse(calls.find(call=>call[0]==='/api/calendar')[1].body).date,'2026-11-30','rapid day selections fetch only the latest debounced date');
  assert.equal(elements.get('printDay').disabled,true,'an older selected_date response does not reveal printable stale events');
  console.log('web UI: dates, Monday grid, stale events, safe text, focus, API errors, headers, busy queue, duplicate print and rapid day selection passed');
})().catch(error=>{console.error(error);process.exitCode=1;});
