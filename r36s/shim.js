// The few browser things the game touches, stood in for natively.
globalThis.window=globalThis;globalThis.ALL_OPEN=1;
globalThis.location={search:'',hash:''};globalThis.devicePixelRatio=1;globalThis.innerWidth=NATIVE.W;globalThis.innerHeight=NATIVE.H;
globalThis.matchMedia=()=>({matches:false});
globalThis.localStorage={getItem:()=>NATIVE.load(),setItem:(k,v)=>NATIVE.store(v)};
const nop=()=>{},blank=new Proxy({},{get:(t,k)=>k=='measureText'?()=>({width:0}):k=='createLinearGradient'?()=>({addColorStop:nop}):nop,set:()=>true});
const dom={},on={};
const el=()=>({style:{setProperty:nop},classList:{add:nop,remove:nop,toggle:nop},dataset:{},children:[],hidden:false,textContent:'',innerHTML:'',setAttribute:nop,
  addEventListener(n,f){on[n]=f},getContext:()=>blank});
CANVAS.getTransform=()=>({a:1});
CANVAS.createRadialGradient=(x,y,r0,a,b,r1)=>{const g={x,y,r0,r1,c:[]};g.addColorStop=(k,v)=>g.c.push(v);return g};
globalThis.document={hidden:false,body:el(),documentElement:el(),addEventListener:nop,querySelectorAll:()=>[],createElement:el,
  getElementById:i=>dom[i]??=i=='c'?Object.assign(el(),{getContext:()=>CANVAS}):el()};
dom.df=el();dom.df.children=[el(),el(),el()];
globalThis.addEventListener=nop;
// timers run from the frame loop
let now=0,tid=0,raf=null;const timers=new Map();
globalThis.performance={now:()=>now};
globalThis.requestAnimationFrame=f=>{raf=f};
globalThis.setTimeout=(f,d=0)=>(timers.set(++tid,{f,at:now+d}),tid);
globalThis.setInterval=(f,d)=>(timers.set(++tid,{f,at:now+d,d}),tid);
globalThis.clearTimeout=globalThis.clearInterval=i=>timers.delete(i);
const runTimers=()=>{for(const[i,t]of timers)if(now>=t.at){t.d?t.at=now+t.d:timers.delete(i);t.f()}};
// sound
const AC={state:'running',get currentTime(){return NATIVE.time()}},TYPE={sine:0,square:1,sawtooth:2,triangle:3};
