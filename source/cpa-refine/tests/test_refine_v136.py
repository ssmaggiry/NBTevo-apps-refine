"""CPA Refine 1.3.6_Test (the car, 2026-12-22), rghook.c: the iPhone sends only what changed, so the next song of the same album comes
without its album (6) and without a cover id (26). The cover of the song before stays then; any id named later starts afresh."""
import shutil
import unittest

try:
    import test_refine_v134 as v134
except ImportError:
    import tests.test_refine_v134 as v134

lanes = v134.lanes
JPEG, JPEG2 = v134.JPEG, v134.JPEG2


def np_msg(title=None, album=None, art=None):
    inner = b''
    if title is not None:
        inner += lanes.tlv(1, title.encode() + b'\0')
    if album is not None:
        inner += lanes.tlv(6, album.encode() + b'\0')
    if art is not None:
        inner += lanes.tlv(26, bytes([art]))
    return (0x5001, lanes.tlv(0, inner))


def cover(fid, data):
    return (0xC0, bytes([fid]) + data)


@unittest.skipUnless(shutil.which('clang'), 'clang not found')
class SameAlbum(unittest.TestCase):
    setUpClass = classmethod(v134.Covers.setUpClass.__func__)
    tearDownClass = classmethod(v134.Covers.tearDownClass.__func__)
    run_msgs = v134.Covers.run_msgs

    def nps(self, *msgs):
        out, c1, _ = self.run_msgs(*msgs)
        return [l for l in out if l.startswith('NP')], c1

    def test_cover_stays(self):
        out, c1 = self.nps(np_msg('Song A', 'Album 1'), np_msg(art=0x83), cover(0x83, JPEG), np_msg('Song B'), np_msg('Song C'))
        self.assertEqual(out[-3:], ['NP 1 -1'] * 3)  # the same number: the widget does not decode it again nor wait
        self.assertEqual(c1, JPEG)

    def test_other_album(self):
        out, c1 = self.nps(np_msg('Song A', 'Album 1', 0x83), cover(0x83, JPEG), np_msg('Song B'), np_msg('Song C', 'Album 2'),
                           np_msg(art=0x84), cover(0x84, JPEG2))
        self.assertEqual(out[2:], ['NP 1 -1', 'NP -1 -1', 'NP -1 -1', 'NP 2 -1'])
        self.assertEqual(c1, JPEG2)

    def test_own_cover_named_after(self):
        """a new id after the title: that song's own picture, shown as its first; the kept one gone meanwhile"""
        out, c1 = self.nps(np_msg('Song A', 'Album 1', 0x83), cover(0x83, JPEG), np_msg('Song B'), np_msg(art=0x84),
                           cover(0x84, JPEG2))
        self.assertEqual(out[2:], ['NP 1 -1', 'NP -1 -1', 'NP 2 -1'])
        self.assertEqual(c1, JPEG2)

    def test_same_id_again(self):
        out, _ = self.nps(np_msg('Song A', 'Album 1', 0x83), cover(0x83, JPEG), np_msg('Song B'), np_msg(art=0x83))
        self.assertEqual(out[-1], 'NP 1 -1')

    def test_skipped_while_the_cover_comes(self):
        """the next song before the album's cover arrived: it is the next song's too"""
        out, c1 = self.nps(np_msg('Song A', 'Album 1', 0x83), np_msg('Song B'), cover(0x83, JPEG))
        self.assertEqual(out, ['NP -1 -1', 'NP -1 -1', 'NP 1 -1'])
        self.assertEqual(c1, JPEG)

    def test_no_album_name(self):
        """no album known (or an empty one): nothing says the picture is the same, so it is cleared as before"""
        for album in (None, ''):
            out, _ = self.nps(np_msg('Song A', album, 0x83), cover(0x83, JPEG), np_msg('Song B'))
            self.assertEqual(out[-1], 'NP -1 -1')


if __name__ == '__main__':
    unittest.main()
