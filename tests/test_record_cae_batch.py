"""Only a validated recording can supersede a batch and release its frames."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import record_cae_batch as recording


class RecordingRetention(unittest.TestCase):
    def test_replacement_and_failure(self):
        with tempfile.TemporaryDirectory() as root, patch.object(recording, "ROOT", Path(root)):
            source = Path(root) / "capture"
            frames = source / "sketch"
            frames.mkdir(parents=True)
            (source / "tour.log").write_text("tour PASS\nMCP PASS\nE02I PASS\n")
            (frames / "steps.txt").write_text("0 test\n")
            keep = frames / "notes.txt"
            keep.write_text("keep")
            jpeg = frames / "100.jpg"
            jpeg.write_bytes(b"frame")
            updated = frames / "200.jpg"
            updated.write_bytes(b"old")
            target = Path(root) / "docs" / "p0-e02i"
            target.mkdir(parents=True)
            (target / "verification.md").write_text("# review")
            assets = ("E02I.mp4", "checks.txt", "timeline.json", "index.html")
            for name in assets:
                (target / name).write_bytes(b"verified")

            def publish(out, *_):
                (out / assets[0]).write_bytes(b"partial")
                if fail:
                    raise ValueError("invalid timeline")
                for name in assets:
                    (out / name).write_bytes(b"complete")
                updated.write_bytes(b"new frame arrived")

            with patch.object(recording, "publish", publish):
                fail = True
                with self.assertRaises(ValueError):
                    recording.build("E02I", [f"tour=title={source}"], None, True)
                for name in assets:
                    self.assertEqual((target / name).read_bytes(), b"verified")
                self.assertTrue(jpeg.exists())
                fail = False
                recording.build("E02I", [f"tour=title={source}"], None, True)
                for name in assets:
                    self.assertEqual((target / name).read_bytes(), b"complete")
                self.assertFalse(jpeg.exists())
                self.assertEqual(updated.read_bytes(), b"new frame arrived")
                self.assertTrue(keep.exists())
                self.assertTrue((source / "tour.log").exists())
                self.assertTrue((frames / "steps.txt").exists())


if __name__ == "__main__":
    unittest.main()
