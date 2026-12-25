"""Reference encoder/decoder for the .aidv v1 OLED micro-codec."""

from __future__ import annotations

import struct
from typing import List, Tuple

MAGIC = b"AIDV"
VERSION = 1
VERSION_V2 = 2
VERSION_V3 = 3
WIDTH = 128
HEIGHT = 64
FRAME_BYTES = (WIDTH * HEIGHT) // 8  # 1024
HEADER_FMT = "<4sBBHHIH16s"
HEADER_SIZE = struct.calcsize(HEADER_FMT)  # 32 bytes
PACKET_HDR_FMT = "<BBBBH"
PACKET_HDR_SIZE = struct.calcsize(PACKET_HDR_FMT)  # 6 bytes

FLAG_KEYFRAME = 0x01
FLAG_RAW = 0x02


def encode_rle(diff: bytes) -> Tuple[bool, bytes]:
    """Encode a 1024-byte diff buffer using Byte-RLE; fallback to raw if >= 1024 bytes."""
    if len(diff) != FRAME_BYTES:
        raise ValueError(f"Expected {FRAME_BYTES} bytes, got {len(diff)}")

    out = bytearray()
    n = len(diff)
    i = 0

    while i < n:
        b = diff[i]
        # Zero run (0x00..0x7F -> 1..128 zeros)
        if b == 0:
            run = 1
            while i + run < n and diff[i + run] == 0 and run < 128:
                run += 1
            out.append(run - 1)
            i += run
            continue

        # Repeat run (0x80..0xBF -> 2..65 copies of next byte)
        run = 1
        while i + run < n and diff[i + run] == b and run < 65:
            run += 1
        if run >= 2:
            out.append(0x80 + (run - 2))
            out.append(b)
            i += run
            continue

        # Literal run (0xC0..0xFF -> 1..64 raw bytes)
        lit_start = i
        i += 1
        while i < n and (i - lit_start) < 64:
            cur = diff[i]
            if cur == 0:
                break
            if i + 1 < n and diff[i + 1] == cur:
                break
            i += 1
        lit_len = i - lit_start
        out.append(0xC0 + (lit_len - 1))
        out.extend(diff[lit_start:i])

    if len(out) >= FRAME_BYTES:
        return True, bytes(diff)
    return False, bytes(out)


def decode_rle(payload: bytes, is_raw: bool) -> bytes:
    """Decode a Byte-RLE or raw payload into a 1024-byte diff buffer."""
    if is_raw:
        if len(payload) != FRAME_BYTES:
            raise ValueError(f"Raw payload must be {FRAME_BYTES} bytes, got {len(payload)}")
        return bytes(payload)

    out = bytearray(FRAME_BYTES)
    in_pos = 0
    out_pos = 0
    n = len(payload)

    while in_pos < n and out_pos < FRAME_BYTES:
        ctrl = payload[in_pos]
        in_pos += 1
        if ctrl <= 0x7F:
            count = min(ctrl + 1, FRAME_BYTES - out_pos)
            # Zero-initialized bytearray already holds 0x00
            out_pos += count
        elif ctrl <= 0xBF:
            if in_pos >= n:
                raise ValueError("Truncated repeat run")
            val = payload[in_pos]
            in_pos += 1
            count = min((ctrl - 0x80) + 2, FRAME_BYTES - out_pos)
            out[out_pos : out_pos + count] = bytes([val]) * count
            out_pos += count
        else:
            count = min((ctrl - 0xC0) + 1, FRAME_BYTES - out_pos)
            if in_pos + count > n:
                raise ValueError("Truncated literal run")
            out[out_pos : out_pos + count] = payload[in_pos : in_pos + count]
            in_pos += count
            out_pos += count

    if out_pos != FRAME_BYTES:
        raise ValueError(f"Decoded length {out_pos} != {FRAME_BYTES}")
    return bytes(out)


def encode_aidv(
    frames_1024: List[bytes],
    rgbs: List[Tuple[int, int, int]],
    fps: int = 15,
    title: str = "UNTITLED",
    keyframe_interval: int = 15,
) -> bytes:
    """Encode a list of 1024-byte SSD1306 vertical-page frames into an .aidv v1 blob."""
    if len(frames_1024) != len(rgbs):
        raise ValueError("frames_1024 and rgbs length mismatch")
    if not (1 <= fps <= 60):
        raise ValueError("fps must be in 1..60")
    if keyframe_interval < 1:
        keyframe_interval = 1

    title_bytes = title.encode("ascii", errors="replace")[:15].ljust(16, b"\x00")
    header = struct.pack(
        HEADER_FMT,
        MAGIC,
        VERSION,
        fps,
        WIDTH,
        HEIGHT,
        len(frames_1024),
        keyframe_interval,
        title_bytes,
    )

    out = bytearray(header)
    prev = bytes(FRAME_BYTES)

    for idx, (frame, rgb) in enumerate(zip(frames_1024, rgbs)):
        if len(frame) != FRAME_BYTES:
            raise ValueError(f"Frame {idx} size {len(frame)} != {FRAME_BYTES}")
        is_key = (idx % keyframe_interval == 0)
        if is_key:
            diff = frame
        else:
            diff = bytes(a ^ b for a, b in zip(frame, prev))

        is_raw, payload = encode_rle(diff)
        flags = (FLAG_KEYFRAME if is_key else 0) | (FLAG_RAW if is_raw else 0)
        r, g, b = (int(rgb[0]) & 0xFF, int(rgb[1]) & 0xFF, int(rgb[2]) & 0xFF)
        out.extend(struct.pack(PACKET_HDR_FMT, flags, r, g, b, len(payload)))
        out.extend(payload)
        prev = frame

    return bytes(out)


def encode_aidv_v2(
    planes_a: List[bytes],
    planes_b: List[bytes],
    rgbs: List[Tuple[int, int, int]],
    fps: int = 15,
    title: str = "UNTITLED",
    keyframe_interval: int = 15,
) -> bytes:
    """Encode 2-plane temporal 3-shade grayscale frames into an .aidv v2 blob."""
    if not (len(planes_a) == len(planes_b) == len(rgbs)):
        raise ValueError("planes_a, planes_b, and rgbs length mismatch")
    if not (1 <= fps <= 60):
        raise ValueError("fps must be in 1..60")
    if keyframe_interval < 1:
        keyframe_interval = 1

    title_bytes = title.encode("ascii", errors="replace")[:15].ljust(16, b"\x00")
    header = struct.pack(
        HEADER_FMT,
        MAGIC,
        VERSION_V2,
        fps,
        WIDTH,
        HEIGHT,
        len(planes_a),
        keyframe_interval,
        title_bytes,
    )

    out = bytearray(header)
    prev_a = bytes(FRAME_BYTES)
    prev_b = bytes(FRAME_BYTES)

    for idx, (pa, pb, rgb) in enumerate(zip(planes_a, planes_b, rgbs)):
        if len(pa) != FRAME_BYTES or len(pb) != FRAME_BYTES:
            raise ValueError(f"Frame {idx} plane size mismatch")
        is_key = (idx % keyframe_interval == 0)
        r, g, b = (int(rgb[0]) & 0xFF, int(rgb[1]) & 0xFF, int(rgb[2]) & 0xFF)

        for plane, prev in ((pa, prev_a), (pb, prev_b)):
            diff = plane if is_key else bytes(x ^ y for x, y in zip(plane, prev))
            is_raw, payload = encode_rle(diff)
            flags = (FLAG_KEYFRAME if is_key else 0) | (FLAG_RAW if is_raw else 0)
            out.extend(struct.pack(PACKET_HDR_FMT, flags, r, g, b, len(payload)))
            out.extend(payload)

        prev_a = pa
        prev_b = pb

    return bytes(out)


def encode_aidv_v3(
    planes_a: List[bytes],
    planes_b: List[bytes],
    planes_c: List[bytes],
    rgbs: List[Tuple[int, int, int]],
    fps: int = 15,
    title: str = "UNTITLED",
    keyframe_interval: int = 15,
) -> bytes:
    """Encode 3-plane phase-staggered 4-shade grayscale frames into an .aidv v3 blob."""
    if not (len(planes_a) == len(planes_b) == len(planes_c) == len(rgbs)):
        raise ValueError("planes_a, planes_b, planes_c, and rgbs length mismatch")
    if not (1 <= fps <= 60):
        raise ValueError("fps must be in 1..60")
    if keyframe_interval < 1:
        keyframe_interval = 1

    title_bytes = title.encode("ascii", errors="replace")[:15].ljust(16, b"\x00")
    header = struct.pack(
        HEADER_FMT,
        MAGIC,
        VERSION_V3,
        fps,
        WIDTH,
        HEIGHT,
        len(planes_a),
        keyframe_interval,
        title_bytes,
    )

    out = bytearray(header)
    prev_a = bytes(FRAME_BYTES)
    prev_b = bytes(FRAME_BYTES)
    prev_c = bytes(FRAME_BYTES)

    for idx, (pa, pb, pc, rgb) in enumerate(zip(planes_a, planes_b, planes_c, rgbs)):
        if len(pa) != FRAME_BYTES or len(pb) != FRAME_BYTES or len(pc) != FRAME_BYTES:
            raise ValueError(f"Frame {idx} plane size mismatch")
        is_key = (idx % keyframe_interval == 0)
        r, g, b = (int(rgb[0]) & 0xFF, int(rgb[1]) & 0xFF, int(rgb[2]) & 0xFF)

        for plane, prev in ((pa, prev_a), (pb, prev_b), (pc, prev_c)):
            diff = plane if is_key else bytes(x ^ y for x, y in zip(plane, prev))
            is_raw, payload = encode_rle(diff)
            flags = (FLAG_KEYFRAME if is_key else 0) | (FLAG_RAW if is_raw else 0)
            out.extend(struct.pack(PACKET_HDR_FMT, flags, r, g, b, len(payload)))
            out.extend(payload)

        prev_a = pa
        prev_b = pb
        prev_c = pc

    return bytes(out)


def decode_aidv(blob: bytes) -> dict:
    """Decode an .aidv v1, v2, or v3 blob and return metadata, frames/planes, rgbs, flags, and keyframe offsets."""
    if len(blob) < HEADER_SIZE:
        raise ValueError("File smaller than header")
    magic, ver, fps, w, h, frame_count, kf_interval, title_raw = struct.unpack(
        HEADER_FMT, blob[:HEADER_SIZE]
    )
    if magic != MAGIC:
        raise ValueError(f"Bad magic: {magic!r}")
    if ver not in (VERSION, VERSION_V2, VERSION_V3) or w != WIDTH or h != HEIGHT:
        raise ValueError(f"Unsupported format v={ver} {w}x{h}")

    title = title_raw.split(b"\x00", 1)[0].decode("ascii", errors="replace")
    pos = HEADER_SIZE
    frames: List[bytes] = []
    planes_b: List[bytes] = []
    planes_c: List[bytes] = []
    rgbs: List[Tuple[int, int, int]] = []
    flags_list: List[int] = []
    payload_lens: List[int] = []
    keyframe_offsets: List[Tuple[int, int]] = []  # (frame_idx, byte_offset)

    cur_a = bytearray(FRAME_BYTES)
    cur_b = bytearray(FRAME_BYTES)
    cur_c = bytearray(FRAME_BYTES)
    planes_per_frame = 3 if ver == VERSION_V3 else (2 if ver == VERSION_V2 else 1)

    for idx in range(frame_count):
        frame_start_offset = pos
        for p in range(planes_per_frame):
            if pos + PACKET_HDR_SIZE > len(blob):
                raise ValueError(f"Truncated packet header at frame {idx} plane {p}")
            flags, r, g, b, plen = struct.unpack(PACKET_HDR_FMT, blob[pos : pos + PACKET_HDR_SIZE])
            pos += PACKET_HDR_SIZE
            if pos + plen > len(blob):
                raise ValueError(f"Truncated packet payload at frame {idx} plane {p}")
            payload = blob[pos : pos + plen]
            pos += plen

            diff = decode_rle(payload, bool(flags & FLAG_RAW))
            target = cur_a if p == 0 else (cur_b if p == 1 else cur_c)
            if flags & FLAG_KEYFRAME:
                target[:] = diff
                if p == 0:
                    keyframe_offsets.append((idx, frame_start_offset))
            else:
                for i in range(FRAME_BYTES):
                    target[i] ^= diff[i]

            if p == 0:
                rgbs.append((r, g, b))
                flags_list.append(flags)
                payload_lens.append(plen)

        frames.append(bytes(cur_a))
        if ver >= VERSION_V2:
            planes_b.append(bytes(cur_b))
        if ver == VERSION_V3:
            planes_c.append(bytes(cur_c))

    result = {
        "version": ver,
        "fps": fps,
        "width": w,
        "height": h,
        "frame_count": frame_count,
        "keyframe_interval": kf_interval,
        "title": title,
        "frames": frames,
        "rgbs": rgbs,
        "flags": flags_list,
        "payload_lens": payload_lens,
        "keyframe_offsets": keyframe_offsets,
    }
    if ver >= VERSION_V2:
        result["planes_a"] = frames
        result["planes_b"] = planes_b
    if ver == VERSION_V3:
        result["planes_c"] = planes_c
    return result


def decode_from_keyframe(blob: bytes, start_frame_idx: int, byte_offset: int, count: int) -> List[bytes]:
    """Verify random-access seeking directly from a recorded keyframe byte offset (v1, v2, or v3 plane A)."""
    _, ver, *_ = struct.unpack(HEADER_FMT, blob[:HEADER_SIZE])
    planes_per_frame = 3 if ver == VERSION_V3 else (2 if ver == VERSION_V2 else 1)
    pos = byte_offset
    cur_a = bytearray(FRAME_BYTES)
    cur_b = bytearray(FRAME_BYTES)
    cur_c = bytearray(FRAME_BYTES)
    out: List[bytes] = []
    for k in range(count):
        for p in range(planes_per_frame):
            flags, _r, _g, _b, plen = struct.unpack(PACKET_HDR_FMT, blob[pos : pos + PACKET_HDR_SIZE])
            pos += PACKET_HDR_SIZE
            payload = blob[pos : pos + plen]
            pos += plen
            diff = decode_rle(payload, bool(flags & FLAG_RAW))
            if k == 0 and p == 0:
                assert flags & FLAG_KEYFRAME, f"Frame {start_frame_idx} is not a keyframe"
            target = cur_a if p == 0 else (cur_b if p == 1 else cur_c)
            if flags & FLAG_KEYFRAME:
                target[:] = diff
            else:
                for i in range(FRAME_BYTES):
                    target[i] ^= diff[i]
        out.append(bytes(cur_a))
    return out
