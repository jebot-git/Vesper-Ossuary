// Run with a repository-root HTTP server and Playwright's Chromium available.
const { chromium } = require('playwright');
const { mkdir, writeFile, readdir, rm } = require('node:fs/promises');
const { resolve } = require('node:path');

const url = process.argv[2] || 'http://127.0.0.1:8174/tools/three_rhythm/remodel/';
const out = process.argv[3] ? resolve(process.argv[3]) : resolve(__dirname, '../../../review/three-roster');
const refreshActor = process.env.VESPER_ROSTER_ACTOR;
const cardWidth = 348, cardHeight = 300, columns = 4, pageLimit = 16;

(async () => {
  const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  try {
    const page = await browser.newPage({ viewport: { width: 480, height: 420 }, deviceScaleFactor: 1 });
    page.on('pageerror', error => console.error(error));
    await page.goto(url, { waitUntil: 'networkidle' });
    const roster = await page.evaluate(async () => (await import('./viewer.mjs')).ready);
    if (refreshActor && !roster.some(actor => actor.id === refreshActor)) throw Error('Unknown resident ' + refreshActor);
    const count = Math.ceil(roster.length / pageLimit);
    const pageSize = Math.ceil(roster.length / count);
    await mkdir(out, { recursive: true });
    const dimensions = [];
    for (let i = 0; i < count; i++) {
      const members = roster.slice(i * pageSize, (i + 1) * pageSize);
      if (refreshActor && !members.some(actor => actor.id === refreshActor)) {
        // Every study GLB has one rest-space skinned mesh at the scene origin.
        // Its exported POSITION bounds supply the common scale for skipped plates.
        dimensions.push(...await page.evaluate(async (members) => Promise.all(members.map(async actor => {
          const file = await (await fetch('../../../review/three-roster/' + actor.file)).arrayBuffer();
          const length = new DataView(file).getUint32(12, true);
          const gltf = JSON.parse(new TextDecoder().decode(new Uint8Array(file,20,length)));
          const pos = gltf.accessors[gltf.meshes[0].primitives[0].attributes.POSITION];
          const x = pos.max[0]-pos.min[0], z = pos.max[2]-pos.min[2];
          return { top: pos.max[1], bottom: pos.min[1], width: (x + .5*z)/Math.hypot(1,.5) };
        })), members));
        continue;
      }
      const result = await page.evaluate(async ({ members, i, count, cardWidth, cardHeight, columns }) => {
        const { captureResident, residentDimensions } = await import('./viewer.mjs');
        const dimensions = [];
        const sheet = document.createElement('canvas');
        const gutter = 10, outer = 20, top = 76, textLine = 50;
        const rows = Math.ceil(members.length / columns);
        sheet.width = columns * (cardWidth + gutter) - gutter + outer * 2;
        sheet.height = rows * (cardHeight + textLine + gutter) - gutter + top + outer;
        const ctx = sheet.getContext('2d');
        ctx.fillStyle = '#151a1a';
        ctx.fillRect(0, 0, sheet.width, sheet.height);
        ctx.fillStyle = '#ede5d7';
        ctx.font = '32px Georgia, serif';
        ctx.fillText('Vesper Ossuary  /  Denizen roster', outer, 49);
        ctx.textAlign = 'right';
        ctx.font = '18px sans-serif';
        ctx.fillStyle = '#c2b398';
        ctx.fillText('Plate ' + (i + 1) + ' of ' + count, sheet.width - outer, 47);
        ctx.textAlign = 'left';
        for (const [index, actor] of members.entries()) {
          const bitmap = new Image();
          bitmap.src = await captureResident(actor.id, cardWidth, cardHeight);
          dimensions.push(residentDimensions());
          await bitmap.decode();
          const x = outer + index % columns * (cardWidth + gutter);
          const y = top + Math.floor(index / columns) * (cardHeight + textLine + gutter);
          ctx.drawImage(bitmap, x, y);
          ctx.fillStyle = '#242725';
          ctx.fillRect(x, y + cardHeight, cardWidth, textLine);
          ctx.fillStyle = '#f1e8da';
          ctx.font = '20px Georgia, serif';
          ctx.fillText(actor.name, x + 12, y + cardHeight + 23, cardWidth - 24);
          ctx.font = '13px sans-serif';
          ctx.fillStyle = '#bcb6a8';
          ctx.fillText(Number(actor.height).toFixed(2) + ' m  ·  ' + actor.triangles.toLocaleString() + ' triangles',
            x + 12, y + cardHeight + 41);
        }
        return { bytes: sheet.toDataURL('image/jpeg', .92).split(',')[1], dimensions };
      }, { members, i, count, cardWidth, cardHeight, columns });
      const filename = resolve(out, 'roster-' + String(i + 1).padStart(2, '0') + '.jpg');
      await writeFile(filename, Buffer.from(result.bytes, 'base64'));
      dimensions.push(...result.dimensions);
      console.log(members.length + ' residents, ' + filename);
    }
    const lineup = await page.evaluate(async ({ roster, dimensions }) => {
      const { captureResident } = await import('./viewer.mjs');
      const width = 235, height = 185, columns = 7, header = 70, nameHeight = 30;
      const floor = Math.min(0, ...dimensions.map(d => d.bottom)) - .035;
      const span = 1.05 * Math.max(...dimensions.map(d => Math.max(d.top - floor, d.width*height/width)));
      const sheet = document.createElement('canvas');
      sheet.width = width * columns;
      sheet.height = header + (height + nameHeight) * Math.ceil(roster.length / columns);
      const ctx = sheet.getContext('2d');
      ctx.fillStyle = '#151a1a';
      ctx.fillRect(0, 0, sheet.width, sheet.height);
      ctx.fillStyle = '#ede5d7';
      ctx.font = '32px Georgia, serif';
      ctx.fillText('Vesper Ossuary  /  Common scale', 18, 46);
      ctx.textAlign = 'right';
      const metre = height / span;
      ctx.fillStyle = '#d9bc87';
      ctx.fillRect(sheet.width - 18 - metre, 42, metre, 2);
      ctx.fillRect(sheet.width - 18 - metre, 36, 1, 8);
      ctx.fillRect(sheet.width - 19, 36, 1, 8);
      ctx.font = '15px sans-serif';
      ctx.fillText('1 m', sheet.width - 18, 30);
      for (const [index, actor] of roster.entries()) {
        const figure = new Image();
        figure.src = await captureResident(actor.id, width, height, { floor, span });
        await figure.decode();
        const x = index % columns * width, y = header + Math.floor(index / columns) * (height + nameHeight);
        ctx.drawImage(figure, x, y);
        ctx.fillStyle = '#e4dfd0';
        ctx.textAlign = 'center';
        ctx.font = '16px Georgia, serif';
        ctx.fillText(actor.name, x + width / 2, y + height + 21, width - 8);
      }
      return sheet.toDataURL('image/jpeg', .92).split(',')[1];
    }, { roster, dimensions });
    await writeFile(resolve(out, 'lineup.jpg'), Buffer.from(lineup, 'base64'));
    console.log(roster.length + ' residents at common scale');
    for (const name of await readdir(out)) {
      const plate=/^roster-(\d{2})\.jpg$/.exec(name);
      if (plate && Number(plate[1])>count) await rm(resolve(out,name));
    }
  } finally {
    await browser.close();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
