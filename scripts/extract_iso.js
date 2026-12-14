const fs = require('fs');
const path = require('path');

const ISO_PATH = process.argv[2];
if (!ISO_PATH || !fs.existsSync(ISO_PATH)) {
  console.error('Uso: node scripts/extract_iso.js "<caminho/para/Crash Bandicoot.bin>"');
  process.exit(1);
}
const OUT_DIR = path.resolve(__dirname, '..', 'streams');

fs.mkdirSync(OUT_DIR, { recursive: true });

const fd = fs.openSync(ISO_PATH, 'r');

function readSector(lba) {
  const buf = Buffer.alloc(2048);
  fs.readSync(fd, buf, 0, 2048, lba * 2352 + 24);
  return buf;
}

function readFile(lba, size) {
  const sectors = Math.ceil(size / 2048);
  const chunks = [];
  for (let i = 0; i < sectors; i++) {
    chunks.push(readSector(lba + i));
  }
  return Buffer.concat(chunks).subarray(0, size);
}

const pvd = readSector(16);
const volId = pvd.subarray(40, 72).toString('ascii').trim();
const rootLba = pvd.readUInt32LE(156 + 2);
const rootSize = pvd.readUInt32LE(156 + 10);

console.log(`Disco detectado: ${volId}`);

const files = [];
function walkDir(lba, size, prefix = '') {
  const sectors = Math.ceil(size / 2048);
  const data = Buffer.concat(Array.from({ length: sectors }, (_, i) => readSector(lba + i)));
  let off = 0;
  while (off < size) {
    const len = data[off];
    if (len === 0) {
      off = (Math.floor(off / 2048) + 1) * 2048;
      continue;
    }
    const extLba = data.readUInt32LE(off + 2);
    const extSize = data.readUInt32LE(off + 10);
    const flags = data[off + 25];
    const nameLen = data[off + 32];
    const name = data.subarray(off + 33, off + 33 + nameLen).toString('ascii');
    if (name !== '\x00' && name !== '\x01') {
      const isDir = !!(flags & 2);
      if (isDir) {
        walkDir(extLba, extSize, prefix + name + '/');
      } else {
        files.push({ isoPath: prefix + name, name: name.replace(/;1$/, ''), lba: extLba, size: extSize });
      }
    }
    off += len;
  }
}

walkDir(rootLba, rootSize);

let extracted = 0;
let totalBytes = 0;
const nsdReports = [];

for (const f of files) {
  if (!/\.NS[DF]$/i.test(f.name)) continue;
  const lower = f.name.toLowerCase();
  const dest = path.join(OUT_DIR, lower);
  const buf = readFile(f.lba, f.size);
  fs.writeFileSync(dest, buf);
  extracted++;
  totalBytes += buf.length;

  if (lower.endsWith('.nsd')) {
    // Parse NSD header according to wurlyfox/c1 src/ns.h
    const pageCount = buf.readInt32LE(1024);
    const ptSize = buf.readUInt32LE(1028);
    const ldatEid = buf.readUInt32LE(1032);
    const hasImg = buf.readInt32LE(1036);
    const imgW = buf.readUInt32LE(1040);
    const imgH = buf.readUInt32LE(1044);
    const pagesOff = buf.readUInt32LE(1048);
    const compCount = buf.readInt32LE(1052);
    const ldatOffset = 1056 + 64 * 4 + ptSize * 8;
    const ldatMagic = ldatOffset + 4 <= buf.length ? buf.readUInt32LE(ldatOffset) : -1;
    const ldatLid = ldatOffset + 8 <= buf.length ? buf.readUInt32LE(ldatOffset + 4) : -1;
    nsdReports.push({ file: lower, pageCount, ptSize, compCount, hasImg, ldatOffset, fileSize: buf.length, ldatMagic, ldatLid });
  }
}

fs.closeSync(fd);
console.log(`Extraidos ${extracted} arquivos (${(totalBytes / (1024 * 1024)).toFixed(2)} MB) para ${OUT_DIR}`);
console.log('Amostra de headers NSD:');
for (const r of nsdReports.slice(0, 10)) {
  console.log(`  ${r.file}: pages=${r.pageCount} ptSize=${r.ptSize} comp=${r.compCount} hasImg=${r.hasImg} ldatOff=${r.ldatOffset}/${r.fileSize} magic=${r.ldatMagic} lid=0x${r.ldatLid.toString(16)}`);
}
const badMagic = nsdReports.filter(r => r.ldatMagic !== 1);
console.log('NSDs com ldatMagic != 1:', badMagic.length, badMagic.slice(0, 5));
