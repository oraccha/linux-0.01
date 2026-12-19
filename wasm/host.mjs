// The host side of Linux 0.01 on WebAssembly (see wasm/arch.c): the hard
// disk, the clock, the keyboard queue, the VGA text screen, and the
// tasks' stacks, which JSPI suspends and resumes. Used by run.mjs (Node)
// and index.html (browser).

export class Halt extends Error {
  constructor() {
    super('Linux halted');
  }
}

const SCREEN = 0xb8000; // VGA text memory, as console.c writes it

// Run f on the next turn of the event loop (setTimeout(0) would wait 4ms
// in a browser once nested).
const nextTurn = (() => {
  if (typeof setImmediate === 'function') return setImmediate;
  const ch = new MessageChannel();
  const q = [];
  ch.port1.onmessage = () => q.shift()();
  return (f) => {
    q.push(f);
    ch.port2.postMessage(0);
  };
})();
export const COLS = 80;
export const ROWS = 25;

// Boot the kernel. wasm: the module's bytes; disk: hd.img, a Uint8Array
// the kernel reads and writes in place; halted(err): the machine stopped.
// Returns { input(bytes), screen() }: type at the keyboard, and read the
// screen as { cells: Uint16Array(80*25) of attr<<8|char, cursor }.
export async function boot({ wasm, disk, halted }) {
  let mem, SP, threadStart;
  const queue = []; // keyboard bytes not yet read
  let wake = null; // ends a pending wfi
  const waiting = new Map(); // suspended tasks: task address -> { resolve, sp }
  const crtc = new Uint8Array(32); // 6845 registers: 12/13 origin, 14/15 cursor
  let crtcIndex = 0;
  const t0 = performance.now();
  let stopped = false;
  const stop = (e) => {
    if (!stopped) {
      stopped = true;
      halted(e);
    }
  };

  // Run task n: start it at entry, or resume it where it switched away.
  function resume(n, entry, sp) {
    if (stopped) return;
    if (entry) {
      waiting.delete(n); // a dead task's stack, if its page is reused
      SP.value = sp;
      threadStart(entry).then(() => stop(new Error('task returned')), stop);
    } else {
      const t = waiting.get(n);
      if (!t) return stop(new Error(`switch_to: no task at 0x${n.toString(16)}`));
      waiting.delete(n);
      SP.value = t.sp;
      t.resolve();
    }
  }

  const host = {
    outb(port, value) {
      if (port === 0x3d4) crtcIndex = value & 31;
      else if (port === 0x3d5) crtc[crtcIndex] = value;
    },
    inb(port) {
      return port === 0x3d5 ? crtc[crtcIndex] : 0;
    },
    disk_rw(write, sector, buf, n) {
      const off = (sector >>> 0) * 512;
      if (off + n > disk.length) return -1;
      const m = new Uint8Array(mem.buffer);
      if (write) disk.set(m.subarray(buf, buf + n), off);
      else m.set(disk.subarray(off, off + n), buf);
      return 0;
    },
    getc() {
      return queue.length ? queue.shift() : -1;
    },
    now() {
      return performance.now() - t0;
    },
    time() {
      return Math.floor(Date.now() / 1000);
    },
    halt() {
      throw new Halt();
    },
    // swtch(old, new): suspend this stack until someone switches back to
    // old, and run new once it has been suspended.
    swtch: new WebAssembly.Suspending((old, nw, entry, sp) => {
      const p = new Promise((resolve) => waiting.set(old >>> 0, { resolve, sp: SP.value }));
      queueMicrotask(() => resume(nw >>> 0, entry, sp));
      return p;
    }),
    // yield: suspend for one turn of the event loop, so that input,
    // timers and drawing are not held up by a busy machine.
    yield: new WebAssembly.Suspending(() => {
      const sp = SP.value;
      return new Promise((resolve) => {
        nextTurn(() => {
          SP.value = sp;
          resolve();
        });
      });
    }),
    // wfi: suspend until input arrives or the timeout passes.
    wfi: new WebAssembly.Suspending((ms) => {
      const sp = SP.value;
      return new Promise((resolve) => {
        const done = () => {
          clearTimeout(timer);
          wake = null;
          SP.value = sp;
          resolve();
        };
        const timer = setTimeout(done, Math.max(1, ms));
        wake = done;
      });
    }),
  };

  const { instance } = await WebAssembly.instantiate(wasm, { host });
  const ex = instance.exports;
  mem = ex.memory;
  SP = ex.__stack_pointer;
  threadStart = WebAssembly.promising(ex.thread_start);
  const pending = new Uint32Array(mem.buffer, ex.pending_addr(), 1);
  // the BIOS leaves the text screen blank, light grey on black
  new Uint16Array(mem.buffer, SCREEN, 0x4000).fill(0x0720);

  WebAssembly.promising(ex.kernel_boot)().then(() => stop(new Error('kernel returned')), stop);

  return {
    input(bytes) {
      for (const b of bytes) queue.push(b);
      pending[0] |= 1;
      if (wake) wake();
    },
    screen() {
      const origin = (crtc[12] << 8) | crtc[13]; // in characters
      const cursor = ((crtc[14] << 8) | crtc[15]) - origin;
      const cells = new Uint16Array(mem.buffer, SCREEN + origin * 2, COLS * ROWS).slice();
      return { cells, cursor };
    },
  };
}

// The screen as text lines (trailing blanks removed).
export function screenText({ cells }) {
  const lines = [];
  for (let y = 0; y < ROWS; y++) {
    let s = '';
    for (let x = 0; x < COLS; x++) {
      const c = cells[y * COLS + x] & 0xff;
      s += c >= 32 && c < 127 ? String.fromCharCode(c) : ' ';
    }
    lines.push(s.replace(/ +$/, ''));
  }
  return lines;
}
