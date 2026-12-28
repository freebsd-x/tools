#!/usr/bin/env python3
"""The picture-taking tool against a made-up desktop: what the desktop tells everyone may come
before the answer, and isn't taken for it.   headless_capture_test.py THE-TOOL"""
import array, os, socket, struct, subprocess, sys, tempfile, threading, unittest

MESSAGE = "<II32sI256s"                    # XBusMessage


class Desktop(threading.Thread):
    """Answers one request: `before` first, then the picture (or, with none, an empty answer)."""

    def __init__(self, path, before, picture=True):
        super().__init__(daemon=True)
        self.before, self.picture = before, picture
        self.at = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        self.at.bind(path)
        self.at.listen(1)

    def run(self):
        s, _ = self.at.accept()
        magic, asked, service, op, _ = struct.unpack(MESSAGE, s.recv(4096))
        for tid, name, code in self.before:
            s.sendmsg([struct.pack(MESSAGE, magic, asked if tid is None else tid, name, op if code is None else code, b"\x07" * 256)], [], socket.MSG_EOR)
        fds = []
        if self.picture:
            f = tempfile.TemporaryFile()
            f.write(bytes([3, 2, 1, 0] * 8))               # 4 by 2, every point (1, 2, 3)
            f.flush()
            fds = [(socket.SOL_SOCKET, socket.SCM_RIGHTS, array.array("i", [f.fileno()]))]
        info = struct.pack("<IIII", 4, 2, 16, 2) if self.picture else b""
        s.sendmsg([struct.pack(MESSAGE, magic, asked, service, op, info)], fds, socket.MSG_EOR)
        s.recv(1)                                          # until it's gone
        s.close()


class Capture(unittest.TestCase):
    def take(self, before, picture=True):
        with tempfile.TemporaryDirectory(dir="/tmp") as d:
            Desktop(d + "/s", before, picture).start()
            got = subprocess.run([TOOL, d + "/out.ppm"], env={**os.environ, "XBUS_SOCKET": d + "/s"}, capture_output=True, text=True, timeout=20)
            made = open(d + "/out.ppm", "rb").read() if os.path.exists(d + "/out.ppm") else None
            return got.returncode, got.stderr, made

    def test_the_answer_alone(self):
        self.assertEqual(self.take([])[::2], (0, b"P6\n4 2\n255\n" + bytes([1, 2, 3] * 8)))

    def test_what_everyone_is_told_comes_first(self):
        first = [(0, b"com.freebsdx.Audio", 5), (0, b"com.freebsdx.Network", 2), (None, b"com.freebsdx.Audio", None),
                 (9, b"com.freebsdx.Headless", None), (None, b"com.freebsdx.Headless", 77)]
        for before in [first[:1], first, first * 40]:
            code, said, made = self.take(before)
            self.assertEqual((code, made), (0, b"P6\n4 2\n255\n" + bytes([1, 2, 3] * 8)), said)

    def test_no_picture_is_said(self):
        code, said, made = self.take([(0, b"com.freebsdx.Audio", 5)], picture=False)
        self.assertEqual((code, made), (1, None))
        self.assertIn("couldn't take the picture", said)


if __name__ == "__main__":
    TOOL = os.path.abspath(sys.argv.pop(1))
    unittest.main()
