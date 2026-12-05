// minimal RGBA8 PNG decoder -> alpha plane (Uint8Array w*h), y from top
const fs=require('fs'),zlib=require('zlib');
module.exports=function(file){const b=fs.readFileSync(file);let p=8,w,h,ct,idat=[];
while(p<b.length){const len=b.readUInt32BE(p),t=b.toString('ascii',p+4,p+8),d=b.slice(p+8,p+8+len);
if(t==='IHDR'){w=d.readUInt32BE(0);h=d.readUInt32BE(4);ct=d[9];if(d[8]!==8||ct!==6)throw new Error('need RGBA8');}
if(t==='IDAT')idat.push(d);p+=12+len;}
const raw=zlib.inflateSync(Buffer.concat(idat)),bpp=4,stride=w*4,out=Buffer.alloc(stride*h),A=new Uint8Array(w*h);
for(let y=0;y<h;y++){const f=raw[y*(stride+1)],src=y*(stride+1)+1,o=y*stride;
for(let x=0;x<stride;x++){const a=x>=bpp?out[o+x-bpp]:0,up=y?out[o-stride+x]:0,c=(y&&x>=bpp)?out[o-stride+x-bpp]:0;let v=raw[src+x];
if(f===1)v+=a;else if(f===2)v+=up;else if(f===3)v+=(a+up)>>1;else if(f===4){const pp=a+up-c,pa=Math.abs(pp-a),pb=Math.abs(pp-up),pc=Math.abs(pp-c);v+=(pa<=pb&&pa<=pc)?a:(pb<=pc?up:c);}
out[o+x]=v&255;}
for(let x=0;x<w;x++)A[y*w+x]=out[o+x*4+3];}
return {w,h,A};};
