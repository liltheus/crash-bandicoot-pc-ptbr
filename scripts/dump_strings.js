const fs = require('fs');
const path = require('path');

const STREAMS_DIR = path.resolve(__dirname, '..', 'streams');
const files = fs.readdirSync(STREAMS_DIR).filter(f => f.endsWith('.nsd')).sort();

const allStrings = new Map(); // string -> Set of files

for (const nsdFile of files) {
  const nsdPath = path.join(STREAMS_DIR, nsdFile);
  const nsfPath = path.join(STREAMS_DIR, nsdFile.replace('.nsd', '.nsf'));
  const nsd = fs.readFileSync(nsdPath);
  const nsf = fs.readFileSync(nsfPath);

  const pageCount = nsd.readInt32LE(1024);
  const ptSize = nsd.readUInt32LE(1028);
  const pagesOff = nsd.readUInt32LE(1048);
  const ldatOff = 1056 + 64 * 4 + ptSize * 8;
  if (ldatOff + 8 > nsd.length || nsd.readUInt32LE(ldatOff) !== 1) continue;

  const base = pagesOff * 2048;
  for (let p = 0; p < pageCount; p++) {
    const pOff = base + p * 0x10000;
    if (pOff + 16 > nsf.length) break;
    const magic = nsf.readUInt16LE(pOff);
    if (magic !== 0x1234) continue;
    const entryCount = nsf.readUInt32LE(pOff + 8);
    if (entryCount > 256) continue;

    for (let e = 0; e < entryCount; e++) {
      const eOff = nsf.readUInt32LE(pOff + 16 + e * 4);
      const absE = pOff + eOff;
      if (absE + 16 > pOff + 0x10000) continue;
      const eMagic = nsf.readUInt32LE(absE);
      if (eMagic !== 0x100ffff) continue;
      const eType = nsf.readInt32LE(absE + 8);
      if (eType !== 11) continue; // GOOL entry!
      const itemCount = nsf.readInt32LE(absE + 12);
      if (itemCount < 6) continue;

      // Item 5 is anims (contains GOOL_ANIM_TYPE_TEXT = 4!)
      const item5Start = absE + nsf.readUInt32LE(absE + 16 + 5 * 4);
      const item5End = absE + nsf.readUInt32LE(absE + 16 + 6 * 4);
      if (item5Start >= item5End || item5End > pOff + 0x10000) continue;

      const animBuf = nsf.subarray(item5Start, item5End);
      // Scan for printable null-terminated ASCII strings (GOOL text entries)
      let cur = '';
      for (let i = 0; i < animBuf.length; i++) {
        const b = animBuf[i];
        if (b >= 0x20 && b <= 0x7e) {
          cur += String.fromCharCode(b);
        } else if (b === 0) {
          if (cur.length >= 2 && /[A-Z]{2,}/.test(cur)) {
            if (!allStrings.has(cur)) allStrings.set(cur, new Set());
            allStrings.get(cur).add(nsdFile.replace('.nsd', ''));
          }
          cur = '';
        } else {
          cur = '';
        }
      }
    }
  }
}

console.log(`Total de strings únicas encontradas em entradas GOOL: ${allStrings.size}`);
const sorted = [...allStrings.entries()].sort((a, b) => a[0].localeCompare(b[0]));
for (const [s, fset] of sorted) {
  console.log(`[${[...fset].join(',')}] ${JSON.stringify(s)}`);
}
