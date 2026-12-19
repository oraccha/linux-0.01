#!/usr/bin/env node
// Run Linux 0.01 on the WebAssembly machine in Node.
//
//   node wasm/run.mjs [--disk out/hd.img] [--save] [--input TEXT]
//                     [--until TEXT] [--timeout SEC]
//
// The disk image is read into memory; --save writes it back at the end.
// On a terminal the VGA screen is drawn live and keys go to the keyboard
// (Ctrl-] quits). Otherwise (or with --input/--until) it runs unattended
// and prints the final screen: --input types TEXT ("\n" for Enter) once
// the shell prompt is up, --until stops once the screen shows TEXT.

import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { boot, screenText, Halt } from './host.mjs';

const here = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const opt = (name, def) => {
  const i = args.indexOf(name);
  return i >= 0 ? args[i + 1] : def;
};
const diskPath = opt('--disk', join(here, '..', 'out', 'hd.img'));
const save = args.includes('--save');
const script = opt('--input', null)?.replace(/\\n/g, '\n');
const until = opt('--until', null);
const timeout = Number(opt('--timeout', 0));
const live = process.stdout.isTTY && !script && !until;

const wasm = readFileSync(join(here, 'linux.wasm'));
const disk = new Uint8Array(readFileSync(diskPath));

let machine;
let last = '';
let scripted = false;

function quit(code) {
  clearInterval(ticker);
  if (machine) {
    const text = screenText(machine.screen()).join('\n').replace(/\n+$/, '');
    if (live) process.stdout.write(`\x1b[H\x1b[2J${text}\n`);
    else process.stdout.write(text + '\n');
  }
  if (save) writeFileSync(diskPath, disk);
  if (process.stdin.isTTY) process.stdin.setRawMode(false);
  process.exit(code);
}

machine = await boot({
  wasm,
  disk,
  halted(e) {
    if (!(e instanceof Halt)) console.error('\n[host]', e);
    setTimeout(() => quit(1), 0);
  },
});

// Look at the screen 30 times a second: draw it, and drive the script.
const ticker = setInterval(() => {
  const scr = machine.screen();
  const lines = screenText(scr);
  const text = lines.join('\n');
  if (text === last) return;
  last = text;
  if (live) {
    const y = Math.floor(scr.cursor / 80) + 1, x = (scr.cursor % 80) + 1;
    process.stdout.write(`\x1b[H${lines.map((l) => l + '\x1b[K').join('\r\n')}\x1b[${y};${x}H`);
  }
  if (script && !scripted && /[#$]$/m.test(text)) {
    scripted = true;
    machine.input(Buffer.from(script));
  }
  if (until && text.includes(until)) quit(0);
}, 33);

if (timeout) {
  setTimeout(() => {
    console.error(`[host] timeout after ${timeout}s`);
    quit(2);
  }, timeout * 1000);
}

if (live) {
  process.stdout.write('\x1b[2J');
  process.stdin.setRawMode(true);
}
process.stdin.on('data', (d) => {
  if (d.includes(0x1d)) quit(0); // Ctrl-]
  // the console has no ICRNL: Enter must arrive as a newline
  machine.input(Buffer.from(d).map((b) => (b === 13 ? 10 : b)));
});
if (!process.stdin.isTTY) process.stdin.resume();
