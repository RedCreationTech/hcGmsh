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


if __name__ == '__main__':
    unittest.main()
