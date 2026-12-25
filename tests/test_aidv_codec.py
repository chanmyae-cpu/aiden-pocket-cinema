"""Unit tests for the .aidv v1 OLED micro-codec."""

import os
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))

from aidv_codec import (
    FLAG_KEYFRAME,
    FLAG_RAW,
    FRAME_BYTES,
    HEADER_SIZE,
    decode_aidv,
    decode_from_keyframe,
    decode_rle,
    encode_aidv,
    encode_rle,
)


def test_stationary_all_zeros():
    zero = bytes(FRAME_BYTES)
    is_raw, payload = encode_rle(zero)
    assert not is_raw, "All-zero frame must RLE-compress"
    assert len(payload) == 8, f"Expected 8 bytes for 1024 zeros, got {len(payload)}"
    assert decode_rle(payload, is_raw) == zero

    blob = encode_aidv([zero, zero, zero], [(0, 0, 0)] * 3, fps=15, title="ZERO_TEST")
    dec = decode_aidv(blob)
    assert dec["payload_lens"] == [8, 8, 8]
    assert dec["frames"] == [zero, zero, zero]
    print("PASS test_stationary_all_zeros")


def test_solid_and_alternating_patterns():
    patterns = [
        bytes([0xFF]) * FRAME_BYTES,
        bytes([0xAA]) * FRAME_BYTES,
        bytes([0x55, 0xAA]) * (FRAME_BYTES // 2),
        bytes([0x00] * 100 + [0xFF] * 50 + list(range(64)) + [0x00] * (FRAME_BYTES - 214)),
    ]
    for pat in patterns:
        is_raw, payload = encode_rle(pat)
        assert decode_rle(payload, is_raw) == pat
    print("PASS test_solid_and_alternating_patterns")


def test_random_noise_raw_fallback():
    rng = random.Random(1337)
    noise = bytes(rng.randrange(256) for _ in range(FRAME_BYTES))
    is_raw, payload = encode_rle(noise)
    assert is_raw, "Incompressible random noise must fall back to raw"
    assert len(payload) == FRAME_BYTES
    assert decode_rle(payload, is_raw) == noise

    blob = encode_aidv([noise], [(12, 34, 56)], fps=20, title="NOISE")
    dec = decode_aidv(blob)
    assert dec["flags"][0] & FLAG_RAW
    assert dec["flags"][0] & FLAG_KEYFRAME
    assert dec["frames"][0] == noise
    assert dec["rgbs"][0] == (12, 34, 56)
    print("PASS test_random_noise_raw_fallback")


def test_50_frame_sequence_and_seek():
    frames = []
    rgbs = []
    for f in range(50):
        buf = bytearray(FRAME_BYTES)
        # Moving bright square across pages
        bx = (f * 2) % 108
        by = 12 + (f % 32)
        for x in range(bx, bx + 16):
            for y in range(by, by + 16):
                buf[(y >> 3) * 128 + x] |= 1 << (y & 7)
        # Static border line for delta efficiency
        for x in range(128):
            buf[x] |= 0x01
            buf[7 * 128 + x] |= 0x80
        frames.append(bytes(buf))
        rgbs.append((f * 5 % 256, 40, 220 - (f * 4 % 200)))

    blob = encode_aidv(frames, rgbs, fps=15, title="SEEK_DEMO_123456789", keyframe_interval=15)
    assert blob[:4] == b"AIDV"
    dec = decode_aidv(blob)
    assert dec["title"] == "SEEK_DEMO_12345"  # truncated to 15 chars
    assert dec["frame_count"] == 50
    assert dec["fps"] == 15
    assert dec["frames"] == frames
    assert dec["rgbs"] == rgbs

    # Verify keyframes at 0, 15, 30, 45
    kf_indices = [k[0] for k in dec["keyframe_offsets"]]
    assert kf_indices == [0, 15, 30, 45], f"Unexpected keyframes: {kf_indices}"

    # Random seek from keyframe 30 for 10 frames
    seek_idx, seek_off = dec["keyframe_offsets"][2]
    seek_frames = decode_from_keyframe(blob, seek_idx, seek_off, 10)
    assert seek_frames == frames[30:40]

    raw_total = 50 * FRAME_BYTES
    ratio = len(blob) / raw_total
    print(f"PASS test_50_frame_sequence_and_seek (encoded={len(blob)}B vs raw={raw_total}B, ratio={ratio:.2%})")


def test_long_literal_boundary():
    # 70 non-repeating non-zero bytes triggers literal run splitting at 64 bytes
    data = bytearray(FRAME_BYTES)
    for i in range(70):
        data[i] = (i + 1) & 0xFF
    is_raw, payload = encode_rle(bytes(data))
    assert not is_raw
    assert decode_rle(payload, is_raw) == bytes(data)
    print("PASS test_long_literal_boundary")


if __name__ == "__main__":
    test_stationary_all_zeros()
    test_solid_and_alternating_patterns()
    test_random_noise_raw_fallback()
    test_50_frame_sequence_and_seek()
    test_long_literal_boundary()
    print("ALL TESTS PASSED")
