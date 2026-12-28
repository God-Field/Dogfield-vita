// Takes pictures of the web client at the size that the Vita shows it, to compare with those of the app.
// node tests/ui/web.mjs URL FOLDER
import {createRequire} from 'node:module';
const {chromium} = createRequire(new URL('../../vendor/Dogfield/package.json', import.meta.url))('playwright');
const [url, folder] = process.argv.slice(2);
const browser = await chromium.launch();
const context = await browser.newContext({viewport: {width: 1104, height: 736}, deviceScaleFactor: 544 / 720, locale: 'en-US'});
const page = await context.newPage();
const shot = async name => { await page.waitForTimeout(250); await page.screenshot({path: `${folder}/web-${name}.png`, clip: {x: 12, y: 8, width: 1080, height: 720}}); console.log(name); };
const run = async (name, steps) => { try { await steps(); if (name) await shot(name); } catch (error) { console.log(name, String(error).split('\n')[0]); } };
page.setDefaultTimeout(2500);
await page.goto(url);
await page.waitForTimeout(1200);
await run('home', async () => { await page.locator('input').first().fill('Vita'); });
await run('menu', async () => { await page.locator('button', {hasText: 'Genesis'}).click(); await page.waitForSelector('.mode-card'); await page.mouse.move(5, 300); });
console.log(await page.evaluate(() => [...document.querySelectorAll('button')].map(button => button.className + '|' + button.textContent).join('\n')));
await run('bible0', async () => { await page.locator('.bar-button', {hasText: 'Bible'}).click(); await page.mouse.move(5, 300); });
for (let i = 1; i < 10; i++) await run(`bible${i}`, async () => {
  await page.locator('.bible-category').nth(i).click();
  if (i > 1) await page.locator('.bible-tile').first().hover();
});
await run('', async () => { await page.locator('.bar-button', {hasText: 'Bible'}).click(); });
await run('password', async () => { await page.locator('.mode-card[data-key="private"]').click(); await page.locator('input').last().fill('abc'); });
await run('lobby', async () => { await page.keyboard.press('Enter'); await page.waitForTimeout(700); await page.mouse.move(5, 300); });
await run('mods', async () => { await page.getByText('Mods (').click(); });
await run('mods-on', async () => { await page.locator('.mod[data-mod="storm"] input[type=checkbox]').first().click(); await page.locator('.mod[data-mod="house-rules"] input[type=checkbox]').first().click(); });
await run('', async () => { await page.keyboard.press('Escape'); });
await run('tiebreak', async () => { await page.locator('.tiebreak-button, [class*=tiebreak]').first().click(); });
await browser.close();
