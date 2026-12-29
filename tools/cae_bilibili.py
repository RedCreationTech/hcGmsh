"""Prepare verified CAE films offline. Use --submit for a group or --sync for the full queue."""
import argparse
import asyncio
import csv
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
from zipfile import ZipFile

from package_cae_review import DOCS, ROOT, VOLUMES

HOME = Path.home() / 'Movies' / 'GMP-ISE-Bilibili'
SERIES = 'GMP-ISE实录'
TOPICS = {
    '00': ('建模与分析操作指南，含早期完整自测', '历史版本无声实录。第一段含 CT 试样参数与 MCP 交接、混凝土自由热膨胀算例。后两段保留早期自测和 R01 至 R13 原始总片，部分画面与指南相同。'),
    '01': ('从 CAE 工作区到作业调度，MCP 如何交接模型', '先看 R14 至 R26 的操作全程，再按分段查看文件交换、多视口和 MCP 专项。专项保留了总片中的部分操作，方便直接定位。'),
    '02': ('草图怎么约束？从样条相切到空间扫掠', '从截面放样和特征修复开始，逐步演示直线、圆弧、样条相切。最后在回折样条上区分等距切点，核对选择与撤销。'),
    '03': ('装配镜像、连续切分与嵌套选区', '移动、镜像或切分实例后，原来的选区还在吗？通过装配树、视口拾取和网格节点回读核对实体与壳面。'),
    '04': ('网格播种、扫掠与质量检查', '沿曲线确定种子位置，检查分区共享网格与单元类型，再通过高亮定位质量问题。包含大网格操作演示。'),
    '05': ('分析步、载荷、绑定与摩擦接触', '检查跨步载荷和幅值，观察绑定面的初始调整及载荷传递。末段通过两对接触面核对共享属性和往复滑移。'),
    '06': ('计算结果怎么查？多视口、时程曲线与断点恢复', '从两组计算结果的时间对齐开始，演示筛选、探查、材料方向与壳截面结果。最后检查中断后恢复和多份历史输出。'),
    '07': ('文件交换、脚本调度、MCP 建模与复合壳', '从文件读写和任务队列开始，转到多视口、MCP 草图和扫掠建模，最后演示壳面拾取、厚度分布与铺层方向。'),
}
HISTORY = [
    ('p0-guide/CAE-guide.mp4', '建模与分析指南', '从平面切分到作业结果，含两轮 CT 试样建模与 Heat-20 本机参考计算。'),
    ('cae-ui-self-test.mp4', 'P0 至 P2 交互自测', '八批交互巡览，覆盖部件、材料、装配、网格、作业和模型复制。本段未重新求解。'),
    ('p0-r13/cae-r01-r13.mp4', 'R01 至 R13 操作总片', '从切分、草图到网格、分析定义、结果查看与文件交换。'),
]
SUPPLEMENTS = [
    ('p0-r26/cae-ui-tour.mp4', '03 文件交换与宏回放', '演示 STEP、IGS、INP 文件交换、宏回放和队列切换。'),
    ('p0-r26/results.mp4', '04 多视口结果联动', '切换计算结果，核对双视口联动、场帧和曲线。'),
    ('p0-mcp/bridge.mp4', '06 桌面桥接查看四面体网格', '通过桌面桥接查看棱柱的四面体网格。'),
]


def inventory():
    groups = {key: [] for key in TOPICS}
    expected = {}
    for folder, code, title, summary in VOLUMES:
        data = json.loads((DOCS / folder / 'timeline.json').read_text())
        path = (DOCS / folder / data['movie']).resolve()
        part = {'R14 – R24': '01 R14至R24', 'R25 – R26': '02 R25至R26',
                'MCP / 45': '05 MCP'}.get(code, code)
        key = code[1:3] if code.startswith('E') else '01'
        expected[path] = data['sha256']
        groups[key].append((path, part + ' ' + title, summary.replace('用 138 两份', '用两份')))
    groups['01'].extend((DOCS / name, title, desc) for name, title, desc in SUPPLEMENTS)
    groups['01'].sort(key=lambda row: row[1])
    seen = set()
    with ZipFile(DOCS / 'GMP-ISE-Review.zip') as archive:
        movies = [s for s in archive.namelist() if s.lower().endswith('.mp4')]
        result = {}
        for key, rows in groups.items():
            result[key] = []
            for path, title, desc in rows:
                name = path.relative_to(DOCS).as_posix()
                member = 'docs/' + name
                if member in seen or member not in movies or not path.is_file():
                    raise ValueError(member)
                digest = sha256(path.read_bytes()).hexdigest()
                if digest != expected.get(path, digest) or digest != sha256(archive.read(member)).hexdigest():
                    raise ValueError('视频与验收包或时间轴不一致 ' + name)
                seen.add(member)
                result[key].append(dict(file=member, title=title, desc=desc, sha256=digest))
        if len(movies) != len(seen):
            raise ValueError('未编目或重复的 MP4 ' + repr(set(movies) - seen))
    for name, title, desc in HISTORY:
        path = DOCS / name
        if path.is_symlink() or not path.resolve().is_relative_to(DOCS):
            raise ValueError('历史总片路径异常 ' + name)
        if path.is_file():
            result['00'].append(dict(file='docs/' + name, title=title, desc=desc,
                                     sha256=sha256(path.read_bytes()).hexdigest()))
    for rows in result.values():
        for row in rows:
            if re.search(r'https?://|/Users/|192[.]168[.]|password=|token=', row['title'] + row['desc'], re.I):
                raise ValueError('投稿文字需要人工复核 ' + row['file'])
    return result


def save(path, obj):
    tmp = path.with_suffix('.tmp')
    tmp.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + '\n')
    tmp.replace(path)


def prepare():
    HOME.mkdir(parents=True, exist_ok=True)
    groups = inventory()
    save(HOME / 'videos.json', groups)
    return groups


def metadata(key, parts, incremental=False):
    topic, intro = TOPICS[key]
    if len(parts) == 1:
        topic = parts[0]['title']
        intro = parts[0]['desc']
    elif incremental:
        topic = parts[0]['title'] + '等操作'
        intro = '按分段查看本次新增或更新的功能实录。'
    lines = [intro]
    if 1 < len(parts) <= 15:
        lines.extend(f"P{i} {p['title']} · {p['desc']}" for i, p in enumerate(parts, 1))
    elif len(parts) > 15:
        lines.extend(f"P{i} {p['title']}" for i, p in enumerate(parts, 1) if i % 6 == 1 or i == len(parts))
    if key != '00':
        lines.append('GMP-ISE 软件操作实录，采用 AI 合成中文配音。各段对应录制时的版本和测试条件。')
    meta = dict(title=f'{SERIES} {key}｜{topic}（{len(parts)}P）', desc='\n'.join(lines),
                tid=230, copyright=1, tag='GMP-ISE,CAE,有限元,仿真,软件教程,MCP',
                desc_format_id=9999, no_reprint=1, recreate=-1, dynamic='',
                interactive=0, subtitle={'open': 0, 'lan': ''}, web_os=1,
                neutral_mark='作者声明：该视频使用人工智能合成技术')
    if len(meta['desc']) > 1900 or len(meta['title']) > 80:
        raise ValueError('请精简本组标题或简介 ' + key)
    if key == '00':
        meta.pop('neutral_mark')
    return meta


def pending(groups):
    done = {part['sha256'] for post in receipts() for part in post['parts']}
    return {k: [p for p in rows if p['sha256'] not in done] for k, rows in groups.items()}


async def submit(key, parts, uid, cred, groups):
    from bilibili_api import video_uploader as api

    incremental = parts != groups[key]
    meta = metadata(key, parts, incremental)
    cover = HOME / 'covers' / (key + '.png')
    if not cover.exists() or incremental:
        cover.parent.mkdir(exist_ok=True)
        subprocess.run(['ffmpeg', '-y', '-v', 'error', '-i', str(ROOT / parts[0]['file']),
                        '-frames:v', '1', '-vf', 'scale=1146:716', str(cover)], check=True)
    pages = [api.VideoUploaderPage(str(ROOT / p['file']), p['title'], p['desc']) for p in parts]
    state = HOME / (key + '.json')
    post = dict(uid=uid, meta=meta, parts=parts)
    if state.exists():
        old = json.loads(state.read_text())
        if old['parts'] != parts or old['uid'] != uid or old.get('submitting'):
            raise ValueError('请先到创作中心核对未完成的投稿 ' + key)
        if old['meta'] != meta and old['uploaded']:
            # A new batch can be appended while an earlier one is in flight.
            if not old['meta']['title'].startswith(SERIES):
                raise ValueError('已上传内容需要核对 ' + key)
            meta = old['meta']
        old['meta'] = meta
        post = old
    else:
        post['uploaded'] = []
        save(state, post)

    class Uploader(api.VideoUploader):
        async def _upload_page(self, page):
            i = pages.index(page)
            if i < len(post['uploaded']):
                return post['uploaded'][i]
            if i:
                await asyncio.sleep(62)
            for delay in (0, 600, 1800):
                if delay:
                    print(f'暂停 {delay} 秒后从当前分段继续', flush=True)
                    await asyncio.sleep(delay)
                source = Path(page.path)
                if (source.resolve() != source or
                        sha256(source.read_bytes()).hexdigest() != parts[i]['sha256']):
                    raise ValueError('上传期间源文件已变化，请重新核验总包')
                try:
                    data = await asyncio.wait_for(super()._upload_page(page), timeout=420)
                    break
                except api.NetworkException as exc:
                    if exc.status not in (406, 429) or delay == 1800:
                        raise
            post['uploaded'].append({k: data[k] for k in ('filename', 'cid')})
            save(state, post)
            write_index(groups)
            print(key, i + 1, '/', len(parts), page.title, flush=True)
            return data

        async def _submit(self, videos, cover_url=''):
            post['submitting'] = True
            save(state, post)
            return await super()._submit(videos, cover_url)

    result = await Uploader(pages, meta, cred, str(cover)).start()
    if not result or not re.fullmatch(r'BV[0-9a-zA-Z]+', result.get('bvid', '')):
        raise ValueError('没有获取到 BV 号，请核对创作中心')
    post.update(bvid=result['bvid'], aid=result['aid'], status='已投稿，待核对审核及系列收录')
    del post['submitting']
    save(state, post)
    state.rename(HOME / (result['bvid'] + '.json'))
    print('已投稿', result['bvid'], flush=True)


def receipts():
    return [json.loads(p.read_text()) for p in sorted(HOME.glob('BV*.json'))]


def write_index(groups):
    published = {}
    for post in receipts():
        for i, part in enumerate(post['parts'], 1):
            published[part['sha256']] = (post['status'], f"https://www.bilibili.com/video/{post['bvid']}?p={i}")
    for k in groups:
        state = HOME / (k + '.json')
        if state.exists():
            post = json.loads(state.read_text())
            for part in post['parts'][:len(post['uploaded'])]:
                published[part['sha256']] = ('待核对投稿' if post.get('submitting') else '已传文件，尚未投稿', '')
    tmp = HOME / '视频清单.csv.tmp'
    with tmp.open('w', encoding='utf-8-sig', newline='') as out:
        writer = csv.writer(out)
        writer.writerow(['专题', '分段', '功能说明', '状态', '播放地址', '本地源文件', 'SHA256'])
        for k, rows in groups.items():
            for p in rows:
                status, url = published.get(p['sha256'], ('待上传', ''))
                writer.writerow([k, p['title'], p['desc'], status, url, ROOT / p['file'], p['sha256']])
    tmp.replace(HOME / '视频清单.csv')


async def review(args, cred):
    from bilibili_api import channel_series, user, creative_center, video
    if not cred or int((await user.get_self_info(credential=cred))['mid']) != args.uid:
        raise ValueError('登录账号与目标账号不一致')
    series = channel_series.ChannelSeries(uid=args.uid, id_=args.series, credential=cred)
    meta = await series.get_meta()
    if (int(meta['mid']) != args.uid or meta['name'] != SERIES
            or SERIES not in meta['keywords']):
        raise ValueError('系列所属账号、名称或收录关键词不一致')
    visible = set()
    for pn in range(1, 2 + int(meta['total']) // 100):
        page = await series.get_videos(pn=pn)
        visible.update(page.get('aids') or [])
    for post in receipts():
        if post['uid'] != args.uid:
            raise ValueError('本地回执属于其他账号')
        if args.sync and post.get('verified') and post['aid'] in visible:
            continue
        vid = video.Video(bvid=post['bvid'], credential=cred)
        details = await creative_center.get_archive_parts(vid)
        parts = details.get('part_list') or []
        status = details['archive']['state']
        match = (len(post['parts']) == len(post['uploaded']) and
                 [(int(p['cid']), p['part_name']) for p in parts] ==
                 [(int(u['cid']), p['title']) for u, p in zip(post['uploaded'], post['parts'])])
        post['verified'] = match and status == 0 and post['aid'] in visible
        post['status'] = ('已公开并收录' if post['verified'] else
                          '分段待核对' if status == 0 and not match else
                          '已公开，待收录' if status == 0 else
                          {-1: '审核中', -60: '转码中'}.get(status, f'待核对稿件状态 {status}'))
        print(post['bvid'], len(parts), post['status'], flush=True)
        save(HOME / (post['bvid'] + '.json'), post)


async def sync(args, groups, cred):
    await review(args, cred)
    write_index(groups)
    if args.check:
        return
    keys = [args.submit] if args.submit else list(TOPICS)
    for k in keys:
        rows = pending(groups)[k]
        if not rows:
            continue
        state = HOME / (k + '.json')
        if state.exists():
            # Finish exactly the previously staged parts even when new volumes were added.
            chosen = json.loads(state.read_text())['parts']
            if any(p not in rows for p in chosen):
                raise ValueError('在传文件已变化，请核对 ' + k)
            rows = chosen
        await submit(k, rows, args.uid, cred, groups)
        write_index(groups)
        if args.sync:
            await asyncio.sleep(70)
            await review(args, cred)
            write_index(groups)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--submit', choices=TOPICS)
    modes.add_argument('--sync', action='store_true', help='发布当前清单内的所有待投稿录像')
    modes.add_argument('--check', action='store_true', help='仅回读审核与系列状态')
    parser.add_argument('--uid', type=int)
    parser.add_argument('--series', type=int)
    args = parser.parse_args()
    groups = prepare()
    queue = pending(groups)
    for k, rows in queue.items():
        print(k, TOPICS[k][0], '待投稿', len(rows), '/', len(groups[k]))
    try:
        if args.submit or args.sync or args.check:
            if not args.uid or not args.series:
                parser.error('请指定 --uid 和 --series')
            from bili_cli.auth import get_credential
            cred = get_credential('read' if args.check else 'write')
            try:
                asyncio.run(sync(args, groups, cred))
            except Exception as exc:
                # Do not dump third-party request URLs or authentication fields to logs.
                code = getattr(exc, 'code', getattr(exc, 'status', ''))
                detail = str(exc) if type(exc) is ValueError else str(code)
                raise SystemExit(f'队列暂停 {type(exc).__name__} {detail}') from None
    finally:
        write_index(groups)


if __name__ == '__main__':
    import fcntl
    HOME.mkdir(parents=True, exist_ok=True)
    with (HOME / 'queue.lock').open('a') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise SystemExit('已有发布队列在执行，请查看本地视频清单。')
        main()
