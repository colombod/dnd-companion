// The display JPEG remains directly decodable by the dial. A private APP15
// segment holds a bounded, uncropped JPEG and its last framing, in the same save.
const frameHeaderBytes=14, frameSignature=0x51574331; // QWC1
// FF EF | segment length | QWC1 | zoom × 100 | center X | center Y | source JPEG.
// Integers are big-endian; each center coordinate is a fraction of 65535.
function afterJfif(bytes){
 if(bytes.length<6 || bytes[0]!==255 || bytes[1]!==216)return -1;
 return bytes[2]===255 && bytes[3]===224 ? 4+(bytes[4]<<8)+bytes[5] : 2;
}
async function readFrame(file){
 const bytes=new Uint8Array(await file.arrayBuffer()),at=afterJfif(bytes);
 if(at<0 || at+frameHeaderBytes>bytes.length || bytes[at]!==255 || bytes[at+1]!==239)return null;
 const view=new DataView(bytes.buffer,at);
 const end=at+2+view.getUint16(2),zoom=view.getUint16(8)/100;
 if(view.getUint32(4)!==frameSignature || end>bytes.length || end<=at+frameHeaderBytes ||
    zoom<1 || zoom>4 || bytes[at+frameHeaderBytes]!==255 || bytes[at+frameHeaderBytes+1]!==216)return null;
 return {source:file.slice(at+frameHeaderBytes,end,'image/jpeg'),zoom,
  x:view.getUint16(10)/65535,y:view.getUint16(12)/65535};
}
async function writeFrame(display,frame){
 const at=afterJfif(new Uint8Array(await display.slice(0,6).arrayBuffer()));
 if(at<0 || at>=display.size || frame.source.size+frameHeaderBytes-2>65535)throw Error({{js:Image could not fit the dial.}});
 const header=new DataView(new ArrayBuffer(frameHeaderBytes));
 header.setUint16(0,0xffef);header.setUint16(2,frameHeaderBytes-2+frame.source.size);
 header.setUint32(4,frameSignature);header.setUint16(8,Math.round(frame.zoom*100));
 header.setUint16(10,Math.round(frame.x*65535));header.setUint16(12,Math.round(frame.y*65535));
 return new Blob([display.slice(0,at),header.buffer,frame.source,display.slice(at)],{type:'image/jpeg'});
}
function artLimit(kind){return kind==='background'?40960:12288;}
async function prepareFrame(file,kind,saved){
 if(saved){
  const frame=await readFrame(file);
  if(frame)return frame;
 }
 const original=await loadImage(file),canvas=document.createElement('canvas');
 const budget=Math.floor(artLimit(kind)*0.44);
 let side=Math.min(kind==='portrait'?256:360,Math.max(original.width,original.height));
 // Preserve the full aspect ratio, discard photo metadata, and leave room for
 // the separately encoded square. The stored source is reused on every edit.
 for(;;){
  const scale=side/Math.max(original.width,original.height);
  canvas.width=Math.max(1,Math.round(original.width*scale));
  canvas.height=Math.max(1,Math.round(original.height*scale));
  const ctx=canvas.getContext('2d');ctx.fillStyle='#111521';ctx.fillRect(0,0,canvas.width,canvas.height);
  ctx.drawImage(original,0,0,canvas.width,canvas.height);
  for(const quality of [.85,.69,.50]){
   const source=await new Promise(resolve=>canvas.toBlob(resolve,'image/jpeg',quality));
   if(source && source.size<=budget)return {source,zoom:1,x:.5,y:.5};
  }
  if(side<=32)throw Error({{js:Image could not fit the dial.}});
  side=Math.max(32,Math.floor(side*.75));
 }
}
async function finishFrame(canvas,frame,kind){
 const display=await jpeg(canvas,artLimit(kind)-frameHeaderBytes-frame.source.size);
 return writeFrame(display,frame);
}
