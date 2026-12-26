// Optional asset build. The checked-in files keep Node out of the CMake build.
// npm install --prefix build/icon-tools @resvg/resvg-js@2.6.2
// node tools/icons.cjs
const fs = require('node:fs');
const path = require('node:path');
const { Resvg } = require('../build/icon-tools/node_modules/@resvg/resvg-js');
const dir = path.resolve(__dirname, '../assets');
const svg = fs.readFileSync(path.join(dir, 'plumora.svg'));
const png = width => new Resvg(svg, {fitTo: {mode: 'width', value: width}}).render().asPng();
const write = (name, bytes) => fs.writeFileSync(path.join(dir, name), bytes);
write('plumora.png', png(512));

const sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256];
const table = Buffer.alloc(6 + sizes.length * 16);
table.writeUInt16LE(1, 2);
table.writeUInt16LE(sizes.length, 4);
let offset = table.length;
const images = sizes.map((size, index) => {
  const pixels = png(size);
  const at = 6 + index * 16;
  table[at] = table[at + 1] = size % 256;
  table.writeUInt16LE(1, at + 4);
  table.writeUInt16LE(32, at + 6);
  table.writeUInt32LE(pixels.length, at + 8);
  table.writeUInt32LE(offset, at + 12);
  offset += pixels.length;
  return pixels;
});
write('plumora.ico', Buffer.concat([table, ...images]));

function chunk(type, data) {
  const header = Buffer.alloc(8);
  header.write(type, 0, 'ascii');
  header.writeUInt32BE(data.length + 8, 4);
  return Buffer.concat([header, data]);
}
const icons = {icp4:16, icp5:32, icp6:64, ic07:128, ic08:256, ic09:512,
               ic10:1024, ic11:32, ic12:64, ic13:256, ic14:512};
write('plumora.icns', chunk('icns', Buffer.concat(
  Object.entries(icons).map(([key, width]) => chunk(key, png(width)))
)));
