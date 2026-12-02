"""ReMOD import: synthetic patch text only; no ReMOD bytes live in this repository."""
import struct,tempfile,unittest,zlib
from pathlib import Path
from unittest.mock import patch
import remod

SAMPLE='''gametitle=beatmania IIDX 16 EMPRESS (SLPM_552.21)

[LIFT]
patch=1,EE,000D0000,word,12345678
patch=1,EE,001FE284,word,0C03E91B
[OTHER]
patch=1,EE,00100000,word,FFFFFFFF
//orig=001FE284,0C04BEB8
'''

class RemodTests(unittest.TestCase):
    def test_pack_layout(self):
        data=remod.pack(*remod.parse(SAMPLE.encode()))
        magic,version,base,size,count,crc=struct.unpack_from('<6I',data)
        self.assertEqual((magic,version,base,size,count),(0x31444d52,1,0xd0000,0x30000,1))
        self.assertEqual(crc,zlib.crc32(data[24:]))
        self.assertEqual(struct.unpack_from('<3I',data,24),(0x1fe284,0x0c04beb8,0x0c03e91b))
        self.assertEqual(struct.unpack_from('<I',data,36)[0],0x12345678)
        self.assertEqual(len(data),24+12+0x30000)

    def test_rejects(self):
        with self.assertRaises(ValueError):remod.parse(SAMPLE.replace('552.21','552.22').encode())
        with self.assertRaises(ValueError):remod.pack({0x100000:1},{})
        with self.assertRaises(ValueError):remod.pack({0x1f00000:1},{0x1f00000:0})
        with self.assertRaises(ValueError):remod.parse((SAMPLE+'[LIFT]\npatch=1,EE,000D0000,word,00000000\n').encode())
        with tempfile.TemporaryDirectory()as d:
            p=Path(d)/remod.PATCH;p.write_text(SAMPLE)
            with self.assertRaisesRegex(ValueError,'Unsupported ReMOD version'):remod.convert(p)

    def test_install_and_remove(self):
        with tempfile.TemporaryDirectory()as d:
            root=Path(d)/'game';(root/'.megamix').mkdir(parents=True);source=Path(d)/'tool/patches';source.mkdir(parents=True)
            (source/remod.PATCH).write_text(SAMPLE,newline='\n')
            with self.assertRaisesRegex(ValueError,'Not a MEGAMIX'):remod.install(source,root)
            (root/'.megamix/installed.json').write_text('{}')
            import hashlib
            with patch.dict(remod.SUPPORTED,{hashlib.sha256(SAMPLE.encode()).hexdigest():'test'}):
                remod.install(source.parent,root)
            self.assertTrue((root/remod.NAME).is_file())
            remod.remove(root);remod.remove(root)
            self.assertFalse((root/remod.NAME).exists())

if __name__=='__main__':unittest.main()
