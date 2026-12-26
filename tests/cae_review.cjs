const {chromium}=require('playwright-core');
const assert=require('node:assert/strict');
const root=process.cwd()+'/docs/'+(process.argv[2]||'p0-r14-r24')+'/';
const data=require(root+'timeline.json');
(async()=>{
const browser=await chromium.launch({executablePath:process.env.CHROME,headless:true});
try{
const page=await browser.newPage({viewport:{width:1440,height:900}});let errors=[];
page.on('pageerror',e=>errors.push(e.message));
await page.goto(require('node:url').pathToFileURL(root+'index.html').href);
await page.waitForFunction(()=>document.querySelector('video').readyState>=1);
assert.equal(await page.locator('.row').count(),data.rows.length);

for(const g of data.groups){
 await page.selectOption('#group',g.id);
 await page.waitForFunction(t=>Math.abs(document.querySelector('video').currentTime-t)<.051&&document.querySelector('video').readyState>=2,g.start);
 console.log(g.id,g.start,await page.innerText("#code"),await page.evaluate(()=>document.querySelector("video").currentTime));
 assert.ok((await page.innerText('#code')).startsWith(data.rows.find(r=>r.group===g.id).id));
 assert.ok((await page.innerText('#details')).length>70);
}
await page.click('#clear');
for (const step of data.rows){await page.locator('#q').fill(step.id);assert.equal(await page.locator('.row').count(),1)}
await page.click('.row button');
await page.waitForFunction(t=>document.querySelector('video').currentTime>t,data.rows.at(-1).start);
await page.click('#compare summary');await page.fill('[aria-label="GMP初始焦点"]','测试');
await page.click('#mark');
await page.reload();await page.waitForSelector('#caption');
assert.equal(await page.inputValue('[aria-label="GMP初始焦点"]'),'测试');
assert.ok((await page.innerText('#count')).includes('1 / '));
await page.click('#todo');assert.equal(await page.locator('.row').count(),data.rows.length-1);
const d=page.waitForEvent('download');await page.click('#save');
let f=await (await d).path();assert.equal(JSON.parse(require('fs').readFileSync(f,'utf8')).records.at(-1).comparison.GMP.初始焦点,'测试');assert.equal(JSON.parse(require('fs').readFileSync(f,'utf8')).records.filter(r=>r.checked).length,1);
await page.setViewportSize({width:390,height:820});
assert.equal(await page.evaluate(()=>document.body.scrollWidth),390);
assert.deepEqual(errors,[]);console.log('PASS:',data.rows.length,'filters',data.groups.length,'seeks, playback, checks, export and mobile');
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
