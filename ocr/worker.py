"""Local-only OCR worker. RGB frames over pipes; never persists images or OCR text."""

import contextlib
import json
import os
import sys
import time
from pathlib import Path

MAX_HEADER = 4096
protocol = sys.stdout
engine = None
engine_language = None


def recognize(payload, array):
    global engine, engine_language

    language = payload.get("language", "multi")
    if language not in ("multi", "french", "korean", "russian"):
        raise ValueError("unsupported_language")
    if engine is None or engine_language != language:
        engine = None
        import rapidocr
        from rapidocr import ModelType, OCRVersion, RapidOCR

        # All three files ship in the pinned wheel. No first-use model download.
        models = Path(rapidocr.__file__).parent / "models"
        paths = {
            "Det": "PP-OCRv6_det_small.onnx",
            "Rec": "PP-OCRv6_rec_small.onnx",
            "Cls": "ch_ppocr_mobile_v2.0_cls_mobile.onnx",
        }
        if not all((models / name).is_file() for name in paths.values()):
            raise RuntimeError("models_missing")
        import requests

        def offline(*args, **kwargs):
            raise RuntimeError("runtime_network_disabled")

        requests.sessions.Session.request = offline
        params = {
            f"{module}.model_path": str(models / name) for module, name in paths.items()
        }
        params.update(
            {
                "Global.log_level": "critical",
                "Det.limit_type": "max",
                "Det.limit_side_len": 1920,
                "EngineConfig.onnxruntime.intra_op_num_threads": 4,
                "EngineConfig.onnxruntime.inter_op_num_threads": 1,
            }
        )
        if language in ("korean", "russian"):
            route = "korean" if language == "korean" else "eslav"
            model = (
                Path(__file__).parent / "models" / f"{route}_PP-OCRv5_rec_mobile.onnx"
            )
            if not model.is_file():
                raise RuntimeError("models_missing")
            params.update(
                {
                    "Rec.model_path": str(model),
                    "Rec.lang_type": route,
                    "Rec.ocr_version": OCRVersion.PPOCRV5,
                    "Rec.model_type": ModelType.MOBILE,
                }
            )
        elif language == "french":
            params["Rec.lang_type"] = "french"
        engine = RapidOCR(params=params)
        engine_language = language
    height, width = array.shape[:2]
    result = engine(array)
    blocks = []
    if result.txts is not None:
        for points, text in zip(result.boxes, result.txts):
            if not text.strip():
                continue
            x0 = max(0.0, float(points[:, 0].min())) / width
            y0 = max(0.0, float(points[:, 1].min())) / height
            x1 = min(float(width), float(points[:, 0].max())) / width
            y1 = min(float(height), float(points[:, 1].max())) / height
            if x1 > x0 and y1 > y0:
                blocks.append({"text": text, "bbox": [x0, y0, x1 - x0, y1 - y0]})
    return blocks


def qr_codes(array):
    import cv2

    detector = cv2.QRCodeDetector()
    gray = cv2.cvtColor(array, cv2.COLOR_RGB2GRAY)
    # A tight selection often removes the quiet zone. Add it on the
    # decoding copy only, after polarity conversion for light-on-dark codes.
    pad = min(64, max(8, min(gray.shape) // 10))
    for inverse in (False, True):
        source = cv2.bitwise_not(gray) if inverse else gray
        candidate = cv2.copyMakeBorder(
            source, pad, pad, pad, pad, cv2.BORDER_CONSTANT, value=255
        )
        ok, values, _, _ = detector.detectAndDecodeMulti(candidate)
        if ok and any(values):
            return list(dict.fromkeys(value for value in values if value))
        value, _, _ = detector.detectAndDecode(candidate)
        if value:
            return [value]
    return []


def process(payload, pixels):
    import numpy as np

    rgb = np.frombuffer(pixels, dtype=np.uint8).reshape(
        payload["height"], payload["width"], 3
    )
    if payload["task"] == "qr":
        return {"codes": qr_codes(rgb)}
    bgr = rgb[:, :, ::-1].copy()
    return {
        "coordinate_system": "normalized",
        "box_format": "xywh",
        "blocks": recognize(payload, bgr),
    }


with open(os.devnull, "w") as quiet:
    while True:
        line = sys.stdin.buffer.readline(MAX_HEADER + 1)
        if not line or len(line) > MAX_HEADER:
            break
        try:
            payload = json.loads(line)
            width, height = payload["width"], payload["height"]
            if min(width, height) < 1 or width * height > 48_000_000:
                break
            length = width * height * 3
            pixels = sys.stdin.buffer.read(length)
            if len(pixels) != length:
                break
        except (ValueError, KeyError, TypeError, OSError):
            break  # Never try to resynchronize in the middle of a binary frame.
        started = time.perf_counter()
        try:
            with contextlib.redirect_stdout(quiet), contextlib.redirect_stderr(quiet):
                response = process(payload, pixels)
            response["elapsed_ms"] = round((time.perf_counter() - started) * 1000)
        except Exception:  # noqa: BLE001 - Never expose model exceptions on the IPC channel.
            response = {"error": "local_ocr_failed"}
        protocol.write(
            json.dumps(response, ensure_ascii=False, separators=(",", ":")) + "\n"
        )
        protocol.flush()
        pixels = payload = response = None
