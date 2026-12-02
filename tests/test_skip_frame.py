"""extxyz_skip_frame: find where frames start without parsing them."""
import ctypes

import pytest

from extxyz import cextxyz

lib = cextxyz.extxyz
FILE_ptr = cextxyz.FILE_ptr
lib.extxyz_ftell64.argtypes = [FILE_ptr]
lib.extxyz_ftell64.restype = ctypes.c_longlong
lib.extxyz_fseek64.argtypes = [FILE_ptr, ctypes.c_longlong, ctypes.c_int]
lib.extxyz_fseek64.restype = ctypes.c_int
lib.extxyz_skip_frame.argtypes = [FILE_ptr, ctypes.POINTER(ctypes.c_int),
                                  ctypes.POINTER(ctypes.c_longlong)]
lib.extxyz_skip_frame.restype = ctypes.c_int

HEADER = 'Lattice="10 0 0 0 10 0 0 0 10" Properties=species:S:1:pos:R:3'


def frame(nat, eol="\n", pad=""):
    lines = [str(nat), HEADER + pad] + ["H %d 0 0" % i for i in range(nat)]
    return "".join(line + eol for line in lines)


def write(path, text):
    # bytes, so that the offsets are those of the text on every platform
    # (write_text would turn each "\n" into "\r\n" on Windows)
    path.write_bytes(text.encode())


def scan(path):
    """-> ([(start, nat), ...], last return value, offset after the last frame)"""
    fp = cextxyz.cfopen(str(path), "rb")
    assert fp
    nat, start = ctypes.c_int(), ctypes.c_longlong()
    frames = []
    end = 0
    while True:
        status = lib.extxyz_skip_frame(fp, ctypes.byref(nat), ctypes.byref(start))
        if status != 1:
            break
        frames.append((start.value, nat.value))
        end = lib.extxyz_ftell64(fp)
    cextxyz.cfclose(fp)
    return frames, status, end


@pytest.mark.parametrize("eol", ["\n", "\r\n"])
def test_offsets_of_frames(tmp_path, eol):
    parts = [frame(2, eol), frame(5, eol), frame(0, eol), frame(3, eol)]
    path = tmp_path / "traj.xyz"
    write(path, "".join(parts))
    frames, status, end = scan(path)
    assert status == 0
    starts, at = [], 0
    for part in parts:
        starts.append(at)
        at += len(part)
    assert frames == list(zip(starts, [2, 5, 0, 3]))
    assert end == at


def test_frames_read_from_their_offsets(tmp_path):
    path = tmp_path / "traj.xyz"
    write(path, frame(2) + frame(4) + frame(3))
    frames, status, _ = scan(path)
    assert status == 0 and len(frames) == 3
    start, nat = frames[1]
    fp = cextxyz.cfopen(str(path), "rb")
    assert lib.extxyz_fseek64(fp, start, 0) == 0
    try:
        got_nat, info, arrays = cextxyz.read_frame_dicts(fp)
    finally:
        cextxyz.cfclose(fp)
    assert got_nat == nat == 4
    assert len(arrays["pos"]) == 4


def test_long_lines_and_blank_lines(tmp_path):
    path = tmp_path / "traj.xyz"
    # a comment line longer than any internal buffer, blank lines between
    # frames and at the end of the file
    first = frame(2, pad=" comment=\"" + "x" * 20000 + "\"")
    write(path, first + "\n\n" + frame(1) + "\n  \n")
    frames, status, _ = scan(path)
    assert status == 0
    assert frames == [(0, 2), (len(first) + 2, 1)]


def test_truncated_last_frame(tmp_path):
    path = tmp_path / "traj.xyz"
    whole = frame(3)
    write(path, whole + frame(4)[:-12])  # two atom lines short
    frames, status, _ = scan(path)
    assert frames == [(0, 3)]
    assert status == -1
    write(path, whole + "4\n")           # only the natoms line
    frames, status, _ = scan(path)
    assert frames == [(0, 3)] and status == -1


def test_not_a_frame(tmp_path):
    path = tmp_path / "traj.xyz"
    write(path, frame(1) + "not a number\n" + frame(1))
    frames, status, _ = scan(path)
    assert frames == [(0, 1)] and status == -1
    write(path, "")
    assert scan(path) == ([], 0, 0)
