"""Unit tests for Modal Blender bundle packing and atomic result materialization."""
from __future__ import annotations

import json
import stat
import tempfile
import unittest
import zlib
from pathlib import Path

import modal_blender


class ModalBlenderBundleTests(unittest.TestCase):
    def test_pack_and_materialize_round_trip(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            buf = root / "scene.bin"
            buf.write_bytes(b"\x01\x02\x03\x04" * 256)
            tex = root / "display.png"
            tex.write_bytes(b"\x89PNG\r\n\x1a\n" + b"texdata" * 32)
            font = root / "Plex-Regular.ttf"
            font.write_bytes(b"TTFDATA" * 32)

            frame_out_0 = root / "out" / "f0.png"
            frame_out_1 = root / "out" / "f1.png"
            blend_out = root / "out" / "scene.blend"

            spec = {
                "buffer": str(buf),
                "materials": [
                    {"name": "screen_a", "texture": str(tex)},
                    {"name": "screen_b", "texture": str(tex)},
                ],
                "objects": [
                    {"name": "label", "geometry": {"kind": "text", "font": str(font)}},
                ],
                "frames": [
                    {"file": str(frame_out_0)},
                    {"file": str(frame_out_1)},
                ],
                "save": str(blend_out),
            }
            scene_json = root / "kitchen.scene.json"
            scene_json.write_text(json.dumps(spec), encoding="utf-8")

            bundle = modal_blender.pack_scene_bundle(scene_json)
            payload = bundle["remote_payload"]
            packed_spec = json.loads(zlib.decompress(payload["spec_zlib"]).decode("utf-8"))

            # Shared texture path should be deduplicated to a single bundled entry.
            self.assertEqual(packed_spec["materials"][0]["texture"], packed_spec["materials"][1]["texture"])
            self.assertEqual(len(payload["files_zlib"]), 3)
            self.assertEqual(zlib.decompress(payload["files_zlib"][packed_spec["buffer"]]), buf.read_bytes())
            self.assertEqual(
                zlib.decompress(payload["files_zlib"][packed_spec["objects"][0]["geometry"]["font"]]),
                font.read_bytes(),
            )
            self.assertEqual(packed_spec["frames"][0]["file"], "outputs/frame_00000.png")
            self.assertEqual(packed_spec["frames"][1]["file"], "outputs/frame_00001.png")
            self.assertEqual(packed_spec["save"], "outputs/scene.blend")

            written = modal_blender.materialize_bundle_result(
                bundle,
                {"frames": [b"png-0", b"png-1"], "blend": b"BLENDER-v512"},
            )
            self.assertEqual(len(written), 3)
            self.assertEqual(frame_out_0.read_bytes(), b"png-0")
            self.assertEqual(frame_out_1.read_bytes(), b"png-1")
            self.assertEqual(blend_out.read_bytes(), b"BLENDER-v512")
            for p in (frame_out_0, frame_out_1, blend_out):
                self.assertEqual(stat.S_IMODE(p.stat().st_mode), 0o644)

    def test_materialize_rejects_frame_count_mismatch(self) -> None:
        bundle = {
            "label": "bad.scene.json",
            "frame_destinations": ["/tmp/unused-0.png", "/tmp/unused-1.png"],
            "save_destination": None,
        }
        with self.assertRaises(RuntimeError):
            modal_blender.materialize_bundle_result(bundle, {"frames": [b"only-one"]})


if __name__ == "__main__":
    unittest.main()
