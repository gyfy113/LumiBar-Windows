const fs=require("fs"),{Resvg}=require("@resvg/resvg-js");
const marks={
 A:'<rect x="2" y="2" width="60" height="60" rx="17" fill="#142d38"/><path d="M18 16h9v23h20v9H18z" fill="white"/><path d="M43 11L32 29h7l-2 8 13-17h-8z" fill="#66e2c1"/>',
 B:'<rect x="2" y="2" width="60" height="60" rx="17" fill="#087e70"/><path d="M14 34h8l6-13 8 23 6-14 3 4h5" stroke="white" stroke-width="5" fill="none" stroke-linecap="round" stroke-linejoin="round"/>',
 C:'<rect x="2" y="2" width="60" height="60" rx="17" fill="#222734"/><path d="M14 36a18 18 0 0 1 36 0" stroke="#ffc36b" stroke-width="7" fill="none" stroke-linecap="round"/><rect x="12" y="43" width="40" height="6" rx="3" fill="#fff"/>',
 D:'<rect x="2" y="2" width="60" height="60" rx="17" fill="#edf1f2"/><rect x="13" y="30" width="9" height="18" rx="4.5" fill="#20303d"/><rect x="27" y="22" width="9" height="26" rx="4.5" fill="#20303d"/><rect x="41" y="14" width="9" height="34" rx="4.5" fill="#09967b"/>'
};
for(const [id,body] of Object.entries(marks)){
 const svg='<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256" viewBox="0 0 64 64">'+body+'</svg>';
 fs.writeFileSync('brand/'+id+'.svg',svg);
 const sizes=[16,20,24,32,40,48,64,128,256],head=Buffer.alloc(6+16*sizes.length),parts=[head];
 head.writeUInt16LE(1,2);head.writeUInt16LE(sizes.length,4);
 let offset=head.length;
 sizes.forEach((w,i)=>{const buf=new Resvg(svg,{fitTo:{mode:"width",value:w}}).render().asPng();let at=6+i*16;head[at]=head[at+1]=w%256;head.writeUInt16LE(1,at+4);head.writeUInt16LE(32,at+6);head.writeUInt32LE(buf.length,at+8);head.writeUInt32LE(offset,at+12);offset+=buf.length;parts.push(buf);if(w===128)fs.writeFileSync('brand/'+id+'.png',buf)});
 fs.writeFileSync('brand/'+id+'.ico',Buffer.concat(parts));
}
fs.copyFileSync('brand/A.ico','res/lumibar.ico')
