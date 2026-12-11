// Test: Im Lernmodus bleibt das gewählte Gerät (z. B. Mic2MIDI) ausgewählt, wenn es sich neu verbindet.
// Aufruf: node app/test/lernmodus_geraetewahl.test.js app/akkord-klaviatur.html
const {JSDOM}=require('jsdom'); const fs=require('fs');
const dom=new JSDOM(fs.readFileSync(process.argv[2],'utf8'),{runScripts:'dangerously',pretendToBeVisual:true,beforeParse(w){
 w.AudioContext=function(){return{}}; const mk=(id,name)=>({id,name,onmidimessage:null});
 const a=mk('a','Keyboard'), b=mk('b','Mic2MIDI'); w.__inputs=new Map([['a',a],['b',b]]);
 w.__acc={inputs:w.__inputs,onstatechange:null}; w.navigator.requestMIDIAccess=async()=>w.__acc; }});
const w=dom.window,d=w.document;
setTimeout(async()=>{ d.querySelector('#midiConnect').click(); await new Promise(r=>setTimeout(r,30));
 const sel=d.querySelector('#midiInputSelect'); sel.value='b'; sel.dispatchEvent(new w.Event('change'));
 w.__inputs.set('c',{id:'c',name:'Neu',onmidimessage:null}); w.__acc.onstatechange();
 console.log('nach Statuswechsel gewählt:', sel.value, d.querySelector('#midiStatus').textContent);
 process.exit(sel.value==='b'?0:1); },50);
