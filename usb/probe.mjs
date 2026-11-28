const identity = /^FIRMWARE image=DIAL\/waveshare-esp32-s3-knob-touch-lcd-1\.8\/(release|dev)\/(\d+\.\d+\.\d+) slot=(app[01]) validity=(-?\d+) stage=(\d+)\b(?: build=([0-9a-f]{8,64})\b)?/;

async function commandReply(port, command, parse, timeout) {
  await port.open({ baudRate: 115200 });
  try {
    const reader = port.readable.getReader();
    const writer = port.writable.getWriter();
    const timer = setTimeout(() => reader.cancel().catch(() => {}), timeout);
    try {
      await writer.write(new TextEncoder().encode(command+"\n"));
      const decoder = new TextDecoder();
      let partial = "";
      while (true) {
        const { done, value } = await reader.read();
        if (done) return null;
        const lines = (partial + decoder.decode(value, { stream: true })).split("\n");
        partial = lines.pop().slice(-1024);
        for (const line of lines) {
          const reply=parse(line);
          if(reply!==null)return reply;
        }
      }
    } finally {
      clearTimeout(timer);
      await reader.cancel().catch(() => {});
      reader.releaseLock();
      writer.releaseLock();
    }
  } finally {
    await port.close();
  }
}

export function readCompanion(port, timeout=2200) {
  return commandReply(port,"STATUS",line=>{
    const m=identity.exec(line);
    if(!m)return null;
    const app={channel:m[1],version:m[2],slot:m[3],validity:Number(m[4]),stage:Number(m[5])};
    if(m[6])app.buildId=m[6];
    return app;
  },timeout);
}

export function pulseCompanion(port) {
  return commandReply(port,"HAPTIC",line=>{
    const m=/^HAPTIC acknowledged=([01])\s*$/.exec(line);
    return m?m[1]==="1":null;
  },1600);
}

// A native USB reset returns before the factory demo has finished starting.
const nextProbe = new WeakMap();

export async function withProcessor(port, { ESPLoader, Transport }, inspect) {
  const remaining = (nextProbe.get(port) || 0) - Date.now();
  if (remaining > 0) await new Promise(resolve => setTimeout(resolve, remaining));
  const transport = new Transport(port);
  const terminal = { clean() {}, writeLine() {}, write() {} };
  const loader = new ESPLoader({ transport, baudrate: 115200, terminal });
  let operationError;
  try {
    await loader.detectChip("default_reset", 2);
    return await inspect(loader);
  } catch (error) {
    operationError = error;
    throw error;
  } finally {
    try {
      // On the native USB Serial/JTAG port, pulse RTS with GPIO0 released.
      // esptool-js 0.7.1's hard_reset only deasserts RTS on this transport.
      if (loader.chip) await loader.after("custom_reset", false, "D0|R1|W150|R0");
    } catch (error) {
      if (!operationError) throw error;
    } finally {
      nextProbe.set(port, Date.now() + 2000);
      if (port.readable || port.writable) {
        try { await transport.disconnect(); }
        catch (error) { if (!operationError) throw error; }
      }
    }
  }
}

export function readProcessor(port, tools) {
  return withProcessor(port, tools, async loader => {
    const chip = loader.chip.CHIP_NAME;
    if (chip !== "ESP32-S3") return { chip };
    await loader.flashSpiAttach(0);
    return { chip, flash: await loader.detectFlashSize() };
  });
}
