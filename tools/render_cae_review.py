"""Generate an offline HTML player. Needs Pandoc only at build time."""
import json
from pathlib import Path
import re
import subprocess

def markdown(source,base=''):
    html=subprocess.check_output(['pandoc','-f','gfm','-t','html5','--wrap=none','--no-highlight'],input=source.encode()).decode()
    return re.sub(r'(href|src)="(?!https?:|#)',lambda m:m.group()+base,html)

def render(folder, title, code, summary, data, docs):
    html=Path(__file__).with_name('cae_review.html').read_text(encoding='utf-8')
    for k,v in {'TITLE':title,'CODE':code,'SUMMARY':summary,'DATA':data,'DOCS':docs}.items():
        if not isinstance(v,str):
            v=json.dumps(v,ensure_ascii=False).replace('</','<\\/')
        html=html.replace('@@'+k+'@@',v)
    (folder/'index.html').write_text(html,encoding='utf-8')

if __name__=='__main__':
    out=Path(__file__).resolve().parents[1]/'docs/p0-r14-r24'
    data=json.loads((out/'timeline.json').read_text(encoding='utf-8'))
    docs={}
    for g in data['groups']:
        path=Path(g['ref'])
        source=(out/path).read_text(encoding='utf-8').split('## 本批录像索引')[0]
        source=re.split(r'## (?:录像)?关键帧',source)[0].strip()
        source=re.sub(r'\[([^\]]+)\]\(cae-ui-tour.mp4[^)]*\)',r'\1',source)
        docs[g['id']]=markdown(source,str(path.parent)+'/')
    render(out,'CAE 交互改造与逐项验收','R14 – R24',
           '从工作区到作业回传，含 R16、R18、R19 补充实录。点击目录定位操作，取消单项停播可连续观看。下方显示对应章节的操作说明与待验范围。',data,docs)
