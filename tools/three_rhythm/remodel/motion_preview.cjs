// Uses the same repository-root HTTP server and Playwright setup as sheets.cjs.
const { chromium } = require('playwright');
const { mkdtemp, rm, writeFile } = require('node:fs/promises');
const { tmpdir } = require('node:os');
const { resolve, join } = require('node:path');
const { execFileSync } = require('node:child_process');
const url = process.argv[2] || 'http://127.0.0.1:8174/tools/three_rhythm/remodel/';
const output = resolve(__dirname, '../../../review/three-roster/attacks.webp');

(async () => {
  const dir = await mkdtemp(join(tmpdir(), 'vesper-three-motion-'));
  const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  try {
    const page = await browser.newPage({ viewport: { width: 480, height: 420 } });
    await page.goto(url);
    const frames = await page.evaluate(async () => {
      const { captureAttack, ready } = await import('./viewer.mjs');
      const actors = await ready;
      const subjects = [
        ['bridle_hound','attack_tackle'], ['ink_surgeon','attack_sweep'],
        ['chasuble_ray','attack_volley'], ['mimic','attack_crush'],
      ];
      const ids = [];
      for (const [preferred,clip] of subjects) {
        const actor=actors.find(a=>a.id===preferred) || actors.find(a=>!ids.includes(a.id) && a.clips.includes(clip));
        if (actor && !ids.includes(actor.id)) ids.push(actor.id);
      }
      const width = 260, height = 250, caption = 52, result = [];
      for (const [column, id] of ids.entries()) {
        const name = actors.find(a => a.id === id).name;
        await captureAttack(id, width, height, (canvas, frame, clip) => {
          if (!result[frame]) {
            const tile = document.createElement('canvas');
            tile.width = width * ids.length;
            tile.height = height + caption;
            result[frame] = tile;
          }
          const ctx = result[frame].getContext('2d');
          const x = column * width;
          ctx.drawImage(canvas, x, 0);
          ctx.fillStyle = '#171c1c';
          ctx.fillRect(x, height, width, caption);
          ctx.font = '20px Georgia, serif';
          ctx.fillStyle = '#eee6d7';
          ctx.fillText(name, x + 14, height + 22, width - 28);
          ctx.font = '13px sans-serif';
          ctx.fillStyle = '#c3b397';
          ctx.fillText(clip.replace(/^attack_/, '').replaceAll('_', ' '), x + 14, height + 41);
        });
      }
      return result.map(canvas => canvas.toDataURL('image/png').split(',')[1]);
    });
    for (const [i, bytes] of frames.entries())
      await writeFile(join(dir, String(i).padStart(3, '0') + '.png'), Buffer.from(bytes, 'base64'));
    execFileSync('ffmpeg', ['-loglevel', 'error', '-y', '-framerate', '20', '-i', join(dir, '%03d.png'),
      '-c:v', 'libwebp_anim', '-quality', '83', '-loop', '0', output], { stdio: 'inherit' });
    console.log(frames.length + ' attack frames, ' + output);
    await page.setViewportSize({ width: 1200, height: 760 });
    await page.selectOption('#actor', 'bridle_hound');
    await page.waitForFunction(() => !document.querySelector('#reset').disabled);
    await page.selectOption('#clip', 'attack_tackle');
    await page.locator('#time').evaluate(slider => {
      slider.value = .4;
      slider.dispatchEvent(new Event('input'));
    });
    await page.click('#compare');
    await page.waitForFunction(() => !document.querySelector('#reference').hidden);
    await page.screenshot({ path: resolve(__dirname, '../../../review/three-roster/design-comparison.jpg'), quality: 90 });
  } finally {
    await browser.close();
    await rm(dir, { recursive: true, force: true });
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
