// The files of an Xbox 360 disc image (XDVDFS). The same reader as installer/lib/xiso.py.
const SECTOR = 2048;
const MAGIC = 'MICROSOFT*XBOX*MEDIA';
// Where the game partition starts: a bare partition, and the disc layouts XGD2, XGD3 and XGD1.
const PARTITIONS = [0, 0xfd90000, 0x2080000, 0x18300000];

const bytes = async (blob, at, size) => new Uint8Array(await blob.slice(at, at + size).arrayBuffer());

// Map of path -> Blob (a part of the image, nothing read yet), or null when it is not an Xbox disc image.
export async function openXiso(image) {
  for (const base of PARTITIONS) {
    const head = await bytes(image, base + 32 * SECTOR, 28);
    if (head.length < 28 || String.fromCharCode(...head.subarray(0, 20)) !== MAGIC) continue;
    const view = new DataView(head.buffer);
    const files = new Map();
    await folder(image, base, view.getUint32(20, true), view.getUint32(24, true), '', files, 0);
    return files;
  }
  return null;
}

async function folder(image, base, sector, size, path, files, depth) {
  if (!size || depth > 16) return;
  if (size > 16 << 20) throw new Error('This disc image is damaged.');
  const data = await bytes(image, base + sector * SECTOR, size);
  const view = new DataView(data.buffer);
  const todo = [0], seen = new Set();
  while (todo.length) {
    const at = todo.pop() * 4;
    if (seen.has(at) || at + 14 > data.length) continue;
    seen.add(at);
    const left = view.getUint16(at, true), right = view.getUint16(at + 2, true);
    if (left === 0xffff) continue;
    if (left) todo.push(left);
    if (right) todo.push(right);
    const first = base + view.getUint32(at + 4, true) * SECTOR, length = view.getUint32(at + 8, true);
    const name = String.fromCharCode(...data.subarray(at + 14, at + 14 + data[at + 13]));
    if (!name || /[\/\\:]/.test(name) || name === '.' || name === '..') throw new Error('This disc image is damaged.');
    if (data[at + 12] & 0x10) await folder(image, base, view.getUint32(at + 4, true), length, `${path}${name}/`, files, depth + 1);
    else if (first + length > image.size) throw new Error(`This disc image is cut short: ${path}${name} is incomplete.`);
    else files.set(path + name, image.slice(first, first + length));
  }
}
