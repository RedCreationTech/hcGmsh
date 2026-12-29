"""Focused offline checks. No login or network access."""
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import cae_bilibili as films


class QueueTests(unittest.TestCase):
    def test_archive_contract(self):
        with TemporaryDirectory() as tmp:
            docs = Path(tmp).resolve() / 'docs'
            folder = docs / 'p0-e02'
            folder.mkdir(parents=True)
            movie = folder / 'E02.mp4'
            movie.write_bytes(b'original')
            digest = films.sha256(movie.read_bytes()).hexdigest()
            (folder / 'timeline.json').write_text(json.dumps(dict(movie=movie.name, sha256=digest)))
            archive = docs / 'GMP-ISE-Review.zip'
            with ZipFile(archive, 'w') as out:
                out.write(movie, 'docs/p0-e02/E02.mp4')
            with patch.multiple(films, DOCS=docs, VOLUMES=[('p0-e02','E02','草图','画圆')],
                                SUPPLEMENTS=[]), patch.object(films, 'probe') as media:
                self.assertNotIn('00', films.TOPICS)
                media.return_value = {'streams': [{'codec_name': 'h264'}]}
                with self.assertRaisesRegex(ValueError, '配音'):
                    films.inventory()
                media.return_value['streams'].append(dict(codec_name='aac', tags=dict(
                    language='zho', handler_name=f'{films.VOICE} {films.RATE}')))
                with self.assertRaisesRegex(ValueError, '字幕'):
                    films.inventory()
                media.return_value['streams'].append(dict(codec_name='mov_text', tags=dict(language='zho')))
                self.assertEqual(films.inventory()['02'][0]['sha256'], digest)
                movie.write_bytes(b'changed')
                with self.assertRaises(ValueError):
                    films.inventory()
                movie.write_bytes(b'original')
                with ZipFile(archive, 'a') as out:
                    out.writestr('other.mp4', b'unlisted')
                with self.assertRaises(ValueError):
                    films.inventory()

    def test_merged_sketch_redirect(self):
        with TemporaryDirectory() as tmp, patch.object(films, 'HOME', Path(tmp)):
            bv = films.PRIMARY['02']
            parts = [dict(sha256=str(i), title=f'草图 {i}', file=f'{i}.mp4', desc='草图')
                     for i in range(1, 13)]
            parts[10]['title'] = 'E02K 大批量草图自动约束'
            retired = films.HOME / 'retired'
            retired.mkdir()
            films.save(retired / 'BV1M72NzFEMP.json', dict(parts=[parts[10]], moved_to=bv, part=11))
            films.save(films.HOME / (bv + '.json'), dict(bvid=bv, status='已公开并收录',
                       meta=films.metadata('02', parts[:11]), parts=parts[:11]))
            groups = {'02': parts}
            self.assertEqual(list(films.plan(groups, ['02'])), [('02', parts[11:])])
            self.assertEqual(films.primary('02')['parts'][-1], parts[10])
            films.write_index(groups)
            index = (films.HOME / '视频清单.csv').read_text(encoding='utf-8-sig')
            row, = [line for line in index.splitlines() if 'E02K' in line]
            self.assertIn(f'已公开并收录,https://www.bilibili.com/video/{bv}?p=11,', row)
            self.assertNotIn('BV1M72NzFEMP', index)

    def test_receipt_and_increment(self):
        with TemporaryDirectory() as tmp, patch.object(films, 'HOME', Path(tmp)):
            first = dict(sha256='v1', file='a.mp4', title='E02 草图', desc='画圆')
            new = dict(first, sha256='v2', title='E02K 批量约束')
            groups = {'02': [first, new]}
            films.save(films.HOME / 'BVtest.json', dict(parts=[first], bvid='BVtest', status='审核中'))
            self.assertEqual(films.pending(groups)['02'], [new])
            meta = films.metadata('02', [new])
            self.assertIn('E02K 批量约束', meta['title'])
            self.assertIn(films.SERIES, meta['title'])
            films.write_index(groups)
            csv = (films.HOME / '视频清单.csv').read_text()
            self.assertIn('BVtest?p=1', csv)
            self.assertEqual(csv.count('待上传'), 1)
            # E02K was published independently. Only append to the designated main BV.
            bv = films.PRIMARY['02']
            old_meta = films.metadata('02', [first])
            upload = dict(cid=10, filename='first')
            base = dict(bvid=bv, aid=11, uid=12, verified=True, status='已公开并收录',
                        parts=[first], uploaded=[upload], meta=old_meta)
            films.save(films.HOME / 'BVtest.json', dict(parts=[first], bvid='BVtest',
                       meta=meta, status='审核中'))
            films.save(films.HOME / (bv + '.json'), base)
            self.assertEqual(films.primary('02'), base)
            original = dict(upload, title=first['title'], desc='线上说明')
            config = dict(archive=dict(old_meta, mid=12, bvid=bv, aid=11, state=0,
                                       cover='原封面'), videos=[original])
            added = [dict(cid=20, title=new['title'], filename='second', desc=new['desc'])]
            payload = films.append_payload(base, config, added)
            self.assertEqual(payload['videos'], [original] + added)
            self.assertEqual(payload['cover'], '原封面')
            self.assertTrue(payload['title'].endswith('（2P）'))
            self.assertTrue(old_meta['title'].endswith('（1P）'))
            receipt = films.merged_receipt(base, dict(parts=[new], uploaded=added, bvid=bv))
            self.assertEqual(receipt['parts'], [first, new])
            self.assertEqual(receipt['uploaded'][0], upload)
            self.assertFalse(receipt['verified'])
            with self.assertRaises(ValueError):
                films.append_payload(base, dict(config, videos=[dict(original, cid=30)]), added)
            with self.assertRaisesRegex(ValueError, '可见性'):
                hidden = dict(config, archive=dict(config['archive'], is_space_hidden=1))
                films.append_payload(base, hidden, added)
            with self.assertRaises(ValueError):
                films.append_payload(dict(base, verified=False), config, added)
            with self.assertRaises(ValueError):
                films.append_payload(base, config, [dict(added[0], cid=10)])
            retired = films.HOME / 'retired'
            retired.mkdir()
            old = dict(first, sha256='retired')
            films.save(retired / 'BVold.json', dict(parts=[old]))
            self.assertEqual(films.pending({'02': [old, first, new, new]})['02'], [new])
            state = films.HOME / '02.json'
            films.save(state, dict(parts=[new], uploaded=[], submitting=True))
            with self.assertRaisesRegex(ValueError, '创作中心'):
                list(films.plan(groups, ['02']))
            films.save(state, dict(parts=[new], uploaded=[]))
            changed = {'02': [dict(new, sha256='v3')]}
            with self.assertRaisesRegex(ValueError, '已变化'):
                list(films.plan(changed, ['02']))


if __name__ == '__main__':
    unittest.main()
