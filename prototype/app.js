
const $=q=>document.querySelector(q)
const paths=[
'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
'M3 3v18h18M7 15l5-6 4 3 5-7',
'M3 10a9 9 0 1 1 1 7M3 4v6h6M12 7v6l4 2',
'M3 4h18v16H3zM3 15h18M7 17.5h.1M10 17.5h.1',
'M3 7h5m5 0h8M3 17h10m5 0h3M8 7a2.5 2.5 0 1 0 5 0 2.5 2.5 0 1 0-5 0M13 17a2.5 2.5 0 1 0 5 0 2.5 2.5 0 1 0-5 0',
'M12 2l10 10-10 10L2 12zM12 8l4 4-4 4-4-4z',
'M5 9a7 7 0 0 1 14 0v6a7 7 0 0 1-14 0zM12 6v4',
'M9 7a3.5 3.5 0 1 0-3 3.5V19a1.5 1.5 0 0 0 3 0zM15 7a3.5 3.5 0 1 1 3 3.5V19a1.5 1.5 0 0 1-3 0z',
'M2 6h20v12H2zM6 10h.1m4 0h.1m4 0h.1m4 0h.1M8 14h8',
'M3 14v-2a9 9 0 0 1 18 0v2M3 13h4v7H5q-2 0-2-2zM21 13h-4v7h2q2 0 2-2z',
'M8 6h8q4 0 5 6l1 5c.5 4-3 4-6-1H8c-3 5-6.5 5-6 1l1-5q1-6 5-6zM6 11h4M8 9v4m7-1h.1m2.9-2h.1',
'M8 3h8l-1 7 4 5H5l4-5zM12 15v6',
'M20 10a8 8 0 1 0-1 7M20 4v6h-6',
'M9 6l6 6-6 6','M15 6l-6 6 6 6','M3 9q9-8 18 0M6 13q6-6 12 0M9 17q3-3 6 0M12 20h.1','M3 9h4l5-4v14l-5-4H3zM16 9q3 3 0 6M19 6q6 6 0 12']
const icon=i=>`<svg class="ico" viewBox="0 0 24 24" aria-hidden="true"><path d="${paths[i]}"/></svg>`
function stripIcon(d){
 if(!charging(d))return icon(6+d.i)
 const id='charge-'+d.i
 const bolt='M7 0H4L-1 7H3L2 12L9 4H5Z'
 return `<svg class="ico charging" viewBox="0 0 24 24" aria-hidden="true"><defs><mask id="${id}" maskUnits="userSpaceOnUse" x="-3" y="-3" width="30" height="30"><rect x="-3" y="-3" width="30" height="30" fill="white" stroke="none"/><path d="${bolt}" fill="black" stroke="black" stroke-width="2.2"/></mask></defs><path d="${paths[6+d.i]}" mask="url(#${id})"/><path d="${bolt}" fill="currentColor" stroke="none"/></svg>`
}
const names=['设备概览','用电分析','充电记录','任务栏','设置','品牌']
const initialDevices=()=>[
 {i:0,name:'ROG Harpe Ace',p:84,mode:'充电中',pin:false},
 {i:1,name:'Redmi Buds 6 青春版',p:70,mode:'在线',pin:false},
 {i:2,name:'IROK MG68 MAX',p:99,mode:'充电中',pin:false},
 {i:3,name:'iKF-V11 MAX',p:90,mode:'在线',pin:false},
 {i:4,name:'炽壳 魔术师',p:100,bars:4,mode:'充电中',pin:false}
]
const devices=initialDevices()
const s={tab:0,size:0,logo:'A',filter:0,id:0,period:0,count:2,start:0,auto:true,hide:true,alert:true,white:true,case:false}
const main=$('.main'),bar=document.createElement('div'),app=$('#app')
bar.className='bar'
const coarse=d=>d.bars!=null
const unknown=d=>d.p<0
const offline=d=>['休眠','离线'].includes(d.mode)
const charging=d=>d.mode==='充电中'&&!unknown(d)
const low=d=>!offline(d)&&!charging(d)&&!coarse(d)&&!unknown(d)&&d.p<=15
const reading=d=>unknown(d)?'—':coarse(d)?`${d.bars}/4`:`${d.p}%`
const readingHtml=d=>unknown(d)?'—':coarse(d)?`${d.bars}<em>/4</em>`:`${d.p}<em>%</em>`
const stripVal=d=>offline(d)?'休眠':unknown(d)?'—':coarse(d)?`${d.bars}/4`:d.p
const tone=d=>offline(d)||unknown(d)?'#9da6ad':charging(d)?'#1c68c8':coarse(d)?(d.bars<=1?'#e87519':d.bars===2?'#daa408':'#0c9371'):d.p<=15?'#bf2d37':d.p<=30?'#e87519':d.p<=50?'#daa408':'#0c9371'
const status=d=>offline(d)?d.mode+' · 上次记录':unknown(d)?'暂无读数':low(d)?'电量低':d.mode
const connect=d=>d.i===2?'2.4G':d.i===4?'KeyLinker HID':d.i===1?'蓝牙':charging(d)?'USB':'2.4G'
const tile=d=>`<span class="tile">${icon(6+d.i)}</span>`
const btn=(key,v,label,cls='',tip='')=>`<button data-key="${key}" data-v="${v}" class="${cls}" ${tip?`title="${tip}" aria-label="${tip}"`:''}>${label}</button>`
const seg=(k,list)=>`<div class="seg">${list.map((x,i)=>btn(k,i,x,s[k]===i?'on':'')).join('')}</div>`
const row=(a,b,c)=>`<div class="row"><div>${a}${b?`<small>${b}</small>`:''}</div>${c}</div>`
const toggle=(k,a,b)=>row(a,b,`<input type="checkbox" class="switch" aria-label="${a}" data-setting="${k}" ${s[k]?'checked':''}>`)
const select=(k,list)=>`<select aria-label="${k==='id'?'选择设备':'设备选择'}" data-setting="${k}">${list.map((x,i)=>`<option value="${i}" ${s[k]===i?'selected':''}>${x}</option>`).join('')}</select>`
const title=(a,b,c='')=>`<div class="title spread"><div><h1>${a}</h1><p>${b}</p></div>${c}</div>`
const track=d=>`<div class="track" style="--tone:${tone(d)};--pct:${unknown(d)?0:coarse(d)?d.bars*25:d.p}%"><i></i></div>`
const part=()=>`左 70%　右 77%${s.case?'　仓 58%':''}`
function chart(d,full=false){
 if(coarse(d)||unknown(d)){
  if(!full)return `<div class="spark muted" style="text-align:right;align-self:flex-end">${coarse(d)?'离散四格':'暂无曲线'}</div>`
  return `<div class="chart muted" style="display:grid;place-items:center;border:1px dashed #e2e5e9;border-radius:8px">${coarse(d)?'设备仅上报四格档位，不绘制百分比曲线与续航估算':'等待设备上报有效电量后记录曲线'}</div>`
 }
 const n=full?[24,14,30][s.period]:18
 const values=Array.from({length:n+1},(_,i)=>{
 const t=n-i
 return Math.min(100,Math.max(4,d.p+(charging(d)?-1.8:1.45)*t+Math.sin(t*.93+d.i)*Math.min(3,t)+(full&&s.period&&t>n*.48?(charging(d)?42:-18):0)))})
 const points=values.map((p,i)=>`${i*300/n},${100-p}`).join(' ')
 return `<svg class="${full?'chart':'spark'}" viewBox="0 -3 300 106" preserveAspectRatio="none" aria-hidden="true">${full?[0,25,50,75,100].map(y=>`<path stroke="#edf0f2" d="M0 ${y}h300"/>`).join(''):''}<polygon points="0,100 ${points} 300,100" fill="${tone(d)}" opacity=".07"/><polyline vector-effect="non-scaling-stroke" fill="none" stroke="${tone(d)}" stroke-width="1.8" points="${points}"/></svg>`
}
function footerNote(d){
 if(offline(d))return '暂停更新'
 if(unknown(d))return '等待设备上报电量'
 if(coarse(d))return charging(d)?'正在充电 · 4/4 不视作已充满':'设备仅上报电量档位'
 if(d.i===1)return part()
 if(d.i===2&&charging(d))return '2.4G 无线充电中'
 if(charging(d))return '预计 18 分钟充满'
 return ['预计剩余 4 天','','预计剩余 3 天','预计剩余 28 小时',''][d.i]
}
function card(d){
 return `<article class="card" data-key="detail" data-v="${d.i}" style="--tone:${tone(d)}"><div class="head">${tile(d)}<div><h2 title="${d.name}">${d.name}</h2><div class="status"><i class="dot"></i>${status(d)}　·　${connect(d)}</div></div>${btn('pin',d.i,icon(11),'pin'+(d.pin?' on':''),d.pin?'取消置顶':'任务栏置顶')}</div><div><div class="spread"><div class="num">${readingHtml(d)}</div>${chart(d)}</div>${track(d)}</div><div class="cardfooter">${footerNote(d)}${btn('detail',d.i,'详情'+icon(13))}</div></article>`
}
const ordered=()=>devices.filter(d=>d.mode!=='离线'&&(!s.hide||d.mode!=='休眠')).sort((a,b)=>s.auto?priority(b)-priority(a)||(unknown(a)?999:a.p)-(unknown(b)?999:b.p):Number(b.pin)-Number(a.pin))
const priority=d=>offline(d)||unknown(d)?-1:charging(d)?2:low(d)?3:d.pin?1:0
function overview(){
 const online=devices.filter(d=>!offline(d))
 return title(names[0],`${online.length} 台在线　·　${online.filter(charging).length} 台充电中　·　${online.filter(low).length} 台低电量`,`<div class="flex">${seg('filter',['已连接','全部'])}${btn('reset',0,icon(12),'outline','重置模拟设备')}</div>`)+
 `<div class="grid">${(s.filter?devices:online).map(card).join('')||'<p>暂无在线设备，请切换到「全部」。</p>'}</div>
 <div class="footsection"><h2>任务栏显示</h2><small>悬停查看详情，滚轮切换设备，右键打开快捷菜单</small></div>
 <div class="box">${row(`默认显示 ${Math.min(ordered().length,s.count)} 台设备`,ordered().slice(0,s.count).map(d=>d.name).join('　·　')||'无设备','<div class="mount"></div>'+btn('tab',3,'调整显示'+icon(13),'outline'))}</div>`
}
function detail(d){
 const modes=(d.i===1||d.i===3)?['在线','休眠','离线']:unknown(d)?['暂无读数','休眠','离线']:['在线','充电中','休眠','离线']
 const barPicker=coarse(d)?row('模拟四格档位','KeyLinker 离散 1–4 格，4/4 充电不伪造 100%',`<div class="flex" style="gap:5px">${[1,2,3,4].map(n=>btn('bars',n,n+'/4',d.bars===n?'outline selected':'outline')).join('')}</div>`):''
 const connNote=d.i===2&&charging(d)?'保持 2.4G 模式识别充电标记（无需拔接收器）':d.i===3?'纯 2.4G 音频 + BLE 被动监听电量（零连接、零干扰）':d.i===4?'KeyLinker HID 四格心跳，不采用 XInput 虚假满电':charging(d)?'保留接收器，合并为一台设备':'无线连接示意'
 return title(names[1],'切换设备，预览不同连接状态',select('id',devices.map(x=>x.name)))+
 `<div class="panel"><div class="spread"><div class="flex">${tile(d)}<div><h2>${d.name}</h2><small>${connect(d)}　·　${status(d)}</small></div></div>${coarse(d)||unknown(d)?'':seg('period',['24 小时','7 天','30 天'])}</div>
 <div class="emph" style="margin:16px 0">${reading(d)} <small>${offline(d)?'上次记录':unknown(d)?'等待设备上报':coarse(d)?'离散档位':'当前电量'}</small></div>${chart(d,true)}${coarse(d)||unknown(d)?'':`<div class="spread muted"><span>${['24 小时','7 天','30 天'][s.period]}前</span><span>现在</span></div>`}</div>
 <div class="duo"><div class="box">${row('模拟设备状态','可在此重新唤醒设备','')}<div class="flex" style="flex-wrap:wrap;padding:14px 0;gap:5px">${modes.map(x=>btn('mode',x,x,d.mode===x?'outline selected':'outline')).join('')}</div>${barPicker}</div><div class="box">${row('任务栏置顶','智能排序下低电量和充电设备优先',btn('pin',d.i,d.pin?'取消置顶':'置顶','outline'))}${d.i===1?toggle('case','模拟开盖',part()):row('连接方式',connNote,connect(d))}</div></div>`
}

function historyView(){
 const list=devices.filter(d=>!coarse(d)&&!unknown(d))
 const meta={0:{t:'今天　18:20',s:24,dur:'进行中'},1:{t:'昨天　15:45',s:18,dur:'51 分钟'},2:{t:'今天　17:10',s:46,dur:'2.4G 充电中'},3:{t:'昨天　21:30',s:40,dur:'65 分钟'}}
 return title(names[2],'最近 7 天 · 仅记录精确百分比设备（档位与未上报设备不计入）')+`<div class="box">${list.map(d=>row(`<div class="flex">${tile(d)}<div>${d.name}<small>${meta[d.i].t}</small></div></div>`,'',`<div style="text-align:right">${meta[d.i].s}% → ${charging(d)?d.p:100}%<small>${charging(d)?meta[d.i].dur:'已完成'}</small></div>`)).join('')}</div>`
}
function taskbar(){
 return title(names[3],'仅添加外设电量图标，其余部分沿用 Windows 当前样式')+
 `<div class="box"><div class="row spread"><div><h3>外设图标预览</h3><small>悬停查看电量，滚轮切换设备</small></div><div class="mount"></div></div>
 ${toggle('white','外设图标固定白字','仅影响外设图标与数字，关闭后跟随系统主题')}</div>
 <div class="box">${row('显示上限','',`<div class="seg">${[1,2,3,4,5].map(n=>btn('count',n,n,s.count===n?'on':'')).join('')}</div>`)}${toggle('auto','智能排序','低电量、充电中、置顶、其余按电量升序')}${toggle('hide','隐藏休眠设备','唤醒后自动回到列表')}</div>`
}
function logos(){
 const labels=['微光','脉动','晨光','电阶']
 return title('选择 LumiBar 图标','点击方案，在左上角和下方对比实际尺寸',btn('tab',0,'返回概览','outline'))+
 `<div class="logos">${Object.keys(marks).map((k,i)=>btn('logo',k,`${marks[k]}<h2>${k}　${labels[i]}</h2><small>${['字母 L 与闪电','电量变化曲线','地平线上的光','三段电量刻度'][i]}</small>`,s.logo===k?'on':'')).join('')}</div>
 <div class="panel"><h2>${s.logo}　${labels[s.logo.charCodeAt(0)-65]}</h2>${['#ffffff','#333c45'].map(bg=>`<div class="flex" style="background:${bg};color:${bg==='#ffffff'?'#57616a':'white'};padding:14px;border-radius:8px;gap:6%;margin-top:10px">${[16,24,32,48].map(x=>`<div style="text-align:center;font-size:11px"><div style="height:54px;display:grid;place-items:center">${marks[s.logo].replaceAll('256',x)}</div>${x} px</div>`).join('')}</div>`).join('')}</div><p class="note">原生预览版暂用方案 A。这里的选择仅在当前页面生效。</p>`
}
function draw(){
 app.className='app '+['','medium','narrow'][s.size]
 $('header').innerHTML=`<div class="brand"><div class="mark">${marks[s.logo]}</div>LumiBar<small>1.0.2　/　模拟数据</small></div><div class="tools">${seg('size',['自适应','中窗','窄窗'])}${s.size?btn('size',0,'还原','resetSize'):''}${btn('tab',5,'图标方案','outline')}</div>`
 $('.side').innerHTML=names.map((n,i)=>(i===4?'<hr>':'')+btn('tab',i,icon(i)+`<span>${n}</span>`,(s.tab===i?'on ':'')+(i===4?'bottom':''),n)).join('')
 main.innerHTML=[overview,()=>detail(devices[s.id]),historyView,taskbar,()=>title('设置','本页的更改仅在当前预览中保留')+`<div class="box">${toggle('alert','低电量提醒','仅精确百分比设备 <= 15% 时提示（四格档位不触发误报）')}${toggle('auto','智能排序','优先显示低电量和正在充电的设备')}${toggle('hide','隐藏休眠设备','仅影响任务栏外设图标')}${row('图标方案','当前使用 '+s.logo,btn('tab',5,'选择'+icon(13),'outline'))}${row('模拟设备','恢复初始电量、置顶和连接状态',btn('reset',0,'重置','outline'))}</div>`,logos][s.tab]()
 main.innerHTML+='<p class="note">1.0.2 交互预览　·　设备、电量和记录均为模拟数据（不访问硬件）</p>'
 $('.mount')?.append(bar)
 drawBar()
}
let popupTimer,resetTimer,toastTimer
function drawBar(){
 const list=ordered(),n=list.length
 bar.innerHTML=`<div class="flex strip">${list.slice(0,s.count).map((_,i)=>{const d=list[(s.start+i)%n];return btn('detail',d.i,`${stripIcon(d)}${stripVal(d)}`,'slot',d.name+' '+(offline(d)?'休眠':reading(d)))}).join('')||btn('tab',0,'暂无设备')}</div><div class="pop hidden"></div>`
 bar.classList.toggle('white',s.white)
 bar.querySelectorAll('.slot').forEach(x=>x.removeAttribute('title'))
}
function toast(msg){
 $('#toast').textContent=msg
 $('#toast').classList.remove('hidden')
 clearTimeout(toastTimer)
 toastTimer=setTimeout(()=>$('#toast').classList.add('hidden'),2000)
}
function step(dir){
 const n=ordered().length
 if(n<=s.count)return
 s.start=(s.start+dir+n)%n
 drawBar()
}
function pop(id){
 clearTimeout(popupTimer)
 const el=bar.querySelector('.pop')
 el.innerHTML=id==null?[0,3,4].map(i=>btn('tab',i,icon(i)+names[i])).join('')+btn('reset',0,icon(12)+'重置模拟设备'):
 ordered().sort((a,b)=>(b.i===id)-(a.i===id)).map(d=>btn('detail',d.i,`${icon(6+d.i)}<div style="flex:1;text-align:left">${d.name}${track(d)}${d.i===1&&!offline(d)?`<small>${part()}</small>`:coarse(d)&&charging(d)?'<small>充电中 · 4 格档位</small>':''}</div>${offline(d)?'休眠':reading(d)}`)).join('')
 el.classList.remove('hidden')
 el.classList.toggle('below',bar.getBoundingClientRect().top<el.offsetHeight+80)
}
bar.onwheel=e=>{if(e.deltaY){e.preventDefault();step(Math.sign(e.deltaY));const slot=document.elementFromPoint(e.clientX,e.clientY)?.closest('.slot');if(slot)pop(+slot.dataset.v)}}
bar.oncontextmenu=e=>{e.preventDefault();pop(null)}
bar.onmouseover=e=>{clearTimeout(resetTimer);clearTimeout(popupTimer);const b=e.target.closest('.slot');if(b&&!b.contains(e.relatedTarget))pop(+b.dataset.v)}
bar.onmouseleave=()=>{popupTimer=setTimeout(()=>bar.querySelector('.pop').classList.add('hidden'),260);resetTimer=setTimeout(()=>{s.start=0;drawBar()},8000)}
document.onkeydown=e=>{if(e.key==='Escape')bar.querySelector('.pop').classList.add('hidden')}
app.onclick=e=>{
 const b=e.target.closest('[data-key]')
 if(!b){bar.querySelector('.pop').classList.add('hidden');return}
 const {key:k,v}=b.dataset
 const last=s.tab
 if(k==='detail'){s.tab=1;s.id=+v}
 else if(k==='pin') devices[v].pin=!devices[v].pin
 else if(k==='mode')devices[s.id].mode=v
 else if(k==='bars'){devices[s.id].bars=+v;devices[s.id].p=(+v)*25}
 else if(k==='reset'){const fresh=initialDevices();devices.forEach((d,i)=>Object.assign(d,fresh[i]));s.case=false;toast('已重置模拟设备')}
 else s[k]=k==='logo'?v:+v
 s.start=0
 draw()
 if(last!==s.tab)main.scrollTop=0
 if(k==='mode'&&s.alert&&v==='在线'&&low(devices[s.id]))toast(devices[s.id].name+' 电量低，请及时充电')
}
app.onchange=e=>{
 const k=e.target.dataset.setting
 if(!k)return
 s[k]=e.target.type==='checkbox'?e.target.checked:+e.target.value
 s.start=0;draw()
 if(k==='alert'&&s.alert&&ordered().some(low))toast('存在低电量设备，请及时充电')
}
draw()
