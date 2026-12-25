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
    encode_aidv_v2,
    encode_aidv_v3,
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


def test_v2_temporal_grayscale_roundtrip_and_seek():
    planes_a, planes_b, rgbs = [], [], []
    for f in range(40):
        pa = bytearray(FRAME_BYTES)
        pb = bytearray(FRAME_BYTES)
        shift = (f * 3) % 128
        for x in range(128):
            col = (x + shift) % 128
            for y in range(64):
                idx = (y >> 3) * 128 + x
                bit = 1 << (y & 7)
                if col >= 42:      # mid-gray + white
                    pa[idx] |= bit
                if col >= 85:      # white highlights only
                    pb[idx] |= bit
        planes_a.append(bytes(pa))
        planes_b.append(bytes(pb))
        rgbs.append((f * 6 % 256, 80, 160))

    blob = encode_aidv_v2(planes_a, planes_b, rgbs, fps=15, title="GRAY_V2_DEMO", keyframe_interval=15)
    dec = decode_aidv(blob)
    assert dec["version"] == 2
    assert dec["title"] == "GRAY_V2_DEMO"
    assert dec["frame_count"] == 40
    assert dec["planes_a"] == planes_a
    assert dec["planes_b"] == planes_b
    assert dec["rgbs"] == rgbs
    assert [k[0] for k in dec["keyframe_offsets"]] == [0, 15, 30]

    seek_idx, seek_off = dec["keyframe_offsets"][1]
    assert decode_from_keyframe(blob, seek_idx, seek_off, 10) == planes_a[15:25]
    raw_v2 = 40 * FRAME_BYTES * 2
    print(f"PASS test_v2_temporal_grayscale_roundtrip_and_seek (encoded={len(blob)}B vs raw2={raw_v2}B, ratio={len(blob)/raw_v2:.2%})")


def test_v3_four_shade_roundtrip_and_seek():
    planes_a, planes_b, planes_c, rgbs = [], [], [], []
    for f in range(36):
        pa = bytearray(FRAME_BYTES)
        pb = bytearray(FRAME_BYTES)
        pc = bytearray(FRAME_BYTES)
        shift = (f * 3) % 128
        for x in range(128):
            col = (x + shift) % 128
            shade = min(3, col // 32)
            for y in range(64):
                idx = (y >> 3) * 128 + x
                bit = 1 << (y & 7)
                phase = (x + y * 2) % 3
                if shade == 1:
                    if phase == 0: pa[idx] |= bit
                    elif phase == 1: pb[idx] |= bit
                    else: pc[idx] |= bit
                elif shade == 2:
                    if phase != 0: pa[idx] |= bit
                    if phase != 1: pb[idx] |= bit
                    if phase != 2: pc[idx] |= bit
                elif shade == 3:
                    pa[idx] |= bit
                    pb[idx] |= bit
                    pc[idx] |= bit
        planes_a.append(bytes(pa))
        planes_b.append(bytes(pb))
        planes_c.append(bytes(pc))
        rgbs.append((f * 7 % 256, 120, 210))

    blob = encode_aidv_v3(planes_a, planes_b, planes_c, rgbs, fps=15, title="HD_4G_DEMO", keyframe_interval=15)
    dec = decode_aidv(blob)
    assert dec["version"] == 3
    assert dec["title"] == "HD_4G_DEMO"
    assert dec["frame_count"] == 36
    assert dec["planes_a"] == planes_a
    assert dec["planes_b"] == planes_b
    assert dec["planes_c"] == planes_c
    assert dec["rgbs"] == rgbs
    assert [k[0] for k in dec["keyframe_offsets"]] == [0, 15, 30]

    seek_idx, seek_off = dec["keyframe_offsets"][1]
    assert decode_from_keyframe(blob, seek_idx, seek_off, 10) == planes_a[15:25]
    raw_v3 = 36 * FRAME_BYTES * 3
    print(f"PASS test_v3_four_shade_roundtrip_and_seek (encoded={len(blob)}B vs raw3={raw_v3}B, ratio={len(blob)/raw_v3:.2%})")


if __name__ == "__main__":
    test_stationary_all_zeros()
    test_solid_and_alternating_patterns()
    test_random_noise_raw_fallback()
    test_50_frame_sequence_and_seek()
    test_long_literal_boundary()
    test_v2_temporal_grayscale_roundtrip_and_seek()
    test_v3_four_shade_roundtrip_and_seek()
    print("ALL TESTS PASSED")
