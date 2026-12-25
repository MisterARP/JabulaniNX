"""Reads an Xbox 360 disc image (XDVDFS): the list of files and their contents."""
import os
import struct

SECTOR = 2048
MAGIC = b'MICROSOFT*XBOX*MEDIA'
# Where the game partition starts in the images people make: a bare partition, and the disc layouts XGD2 / XGD3 / XGD1.
PARTITIONS = (0, 0xFD90000, 0x2080000, 0x18300000)


class NotAnXboxDisc(Exception):
    pass


class Xiso:
    def __init__(self, path):
        self.f = open(path, 'rb')
        for base in PARTITIONS:
            head = self._at(base + 32 * SECTOR, SECTOR)
            if head[:20] == MAGIC and head[-20:] == MAGIC:
                self.base = base
                break
        else:
            raise NotAnXboxDisc(path)
        sector, size = struct.unpack_from('<II', head, 20)
        self.files = {}
        self._folder(sector, size, '', 0)

    def _at(self, offset, size):
        self.f.seek(offset)
        return self.f.read(size)

    def _folder(self, sector, size, path, depth):
        if not size or depth > 16:
            return
        data = self._at(self.base + sector * SECTOR, size)
        todo, seen = [0], set()
        while todo:
            at = todo.pop() * 4
            if at in seen or at + 14 > len(data):
                continue
            seen.add(at)
            left, right, first, length, attributes, n = struct.unpack_from('<HHIIBB', data, at)
            if left == 0xFFFF:
                continue
            todo += [x for x in (left, right) if x]
            name = data[at + 14:at + 14 + n].decode('ascii', 'replace')
            if not name or '/' in name or '\\' in name or ':' in name or name in ('.', '..'):
                raise NotAnXboxDisc(f'bad file name {name!r}')
            if attributes & 0x10:
                self._folder(first, length, path + name + '/', depth + 1)
            else:
                self.files[path + name] = (self.base + first * SECTOR, length)

    def blocks(self, name, size=8 << 20):
        offset, left = self.files[name]
        while left:
            block = self._at(offset, min(size, left))
            if not block:
                raise OSError(f'the image ends inside {name}')
            yield block
            offset += len(block)
            left -= len(block)

    def extract(self, name, dest):
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest + '.part', 'wb') as out:
            for block in self.blocks(name):
                out.write(block)
        os.replace(dest + '.part', dest)
