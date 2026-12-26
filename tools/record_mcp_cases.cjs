// Record the sanitized request/response pairs in the order the tests ran.
const {chromium} = require('playwright-core');
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const toolDir = path.resolve(__dirname, '../docs/p0-mcp');
const cases = require(path.join(toolDir, 'cases.json'));
const order = fs.readFileSync(path.resolve(process.argv[2], 'passed.txt'), 'utf8').trim().split('\n');
const out = path.resolve(process.argv[3], 'cases');
fs.mkdirSync(out);
const html = `<!doctype html><meta charset="utf-8">
<style>
*{box-sizing:border-box}
body{margin:0;background:#eff3f6;font:22px/1.5 system-ui;color:#132d43}
main{margin:34px 48px}
header,footer,section{display:flex;align-items:center;justify-content:space-between;gap:24px}
header{font-family:Menlo,monospace;color:#12665d;font-size:20px}
h1{font:600 36px/1.3 Menlo,monospace;margin:15px 0}
p{min-height:66px;margin:0}
article{background:white;border:1px solid #cddbe3;height:313px;flex:1;min-width:0;border-radius:12px;overflow:hidden}
h2{padding:12px 20px;margin:0;background:#d5e6f3;font-size:20px}
#result{background:#ceebe5}
pre{margin:13px 20px;font:18px/1.39 Menlo,monospace;white-space:pre-wrap;overflow-wrap:anywhere}
footer{margin-top:19px;justify-content:flex-start;background:#fff;padding:18px 20px;border-left:6px solid #068070;border-radius:6px;min-height:104px}
footer b{flex-shrink:0;font-size:19px;color:#046457}
#ruler{background:#d5e1ea;height:5px}
#bar{height:100%;background:#0d8d78}
</style><div id="ruler"><div id="bar"></div></div>
<main><header><span id="id"></span><span>GMP-ISE　/　stdio　·　无界面模式</span></header>
<h1></h1><p></p>
<section><article><h2>请求参数　/　arguments</h2><pre></pre></article>
<article><h2 id="result"></h2><pre></pre></article></section>
<footer><b>验收判据</b><span></span></footer></main>`;

(async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME,headless:true});
  try {
    const page=await browser.newPage({viewport:{width:1368,height:739}});
    await page.setContent(html);
    const steps=[];
    let index=0;
    const slides=order.map(name=>cases.find(c=>c.name===name)).concat(cases.slice(45));
    for (const c of slides) {
      const name=c.name;
      if(c.kind==='桌面实测')continue;
      const t=index*7200;
      steps.push(t+' '+String(c.n).padStart(2,'0')+'  '+c.name+'    '+c.title);
      await page.evaluate(({c,index})=>{
        const find=s=>document.querySelector(s);
        find('#bar').style.width=((index+1)/39*100)+'%';
        find('#id').textContent='TEST-'+String(c.n).padStart(3,'0')+'　/　'+c.title;
        find('h1').textContent=c.name;
        find('p').textContent=c.prompt;
        find('footer span').textContent=c.expected;
        const [q,r]=document.querySelectorAll('pre');
        q.textContent=JSON.stringify(c.params,null,2);
        r.textContent=JSON.stringify(c.actual,null,2);
        find('#result').textContent='实测回执摘要　/　'+c.kind;
        find('#result').style.background=c.kind==='预期拒绝'?'#ffe4bd':'#ceebe5';
        for(const area of [q,r]){
          if(area.scrollHeight>234)area.textContent=area.textContent.split('\n').map(s=>s.trim()).join(' ');
          if(area.scrollHeight>234)area.style.fontSize='16px';
          else area.style.fontSize='18px';
        }
      },{c,index});
      assert.ok(await page.evaluate(()=>Array.from(document.querySelectorAll('article')).every(a=>a.scrollHeight<=a.clientHeight+1)&&document.documentElement.scrollHeight<=739),name);
      // Match Qt's JPEG pixel format. Switching formats resets FFmpeg's
      // fps filter and drops the held frame at the transition.
      const capture=await page.screenshot({type:'png'});
      require('node:child_process').execFileSync('ffmpeg',['-v','error','-i','pipe:0','-pix_fmt','yuvj444p',
        '-frames:v','1','-q:v','2',path.join(out,t+'.jpg')],{input:capture});
      index++;
    }
    assert.equal(index,39);
    fs.copyFileSync(path.join(out,(index-1)*7200+'.jpg'),path.join(out,(index*7200-1200)+'.jpg'));
    fs.writeFileSync(path.join(out,'steps.txt'),steps.join('\n')+'\n');
  }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
