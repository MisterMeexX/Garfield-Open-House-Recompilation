#!/usr/bin/env python3
"""Entpackt das ISO9660-Dateisystem eines MODE2/2352-CD-Images (.bin).

Aufbau eines Rohsektors (Mode 2, CD-ROM XA):
    12 Byte Sync | 4 Byte Header (MSF + Mode) | 8 Byte Subheader | Daten | EDC/ECC
Nutzdaten beginnen bei Offset 24: 2048 Byte (Form 1) bzw. 2324 Byte (Form 2).

Aufruf:
    python tools/extract_cd.py [image.bin] [-o extracted]
"""

import argparse
import struct
import sys
from pathlib import Path

RAW_SECTOR = 2352
DATA_OFFSET = 24
FORM1_SIZE = 2048
FORM2_SIZE = 2324
SYNC = b"\x00" + b"\xff" * 10 + b"\x00"
SUBMODE_FORM2 = 0x20
PVD_LBA = 16
FLAG_DIRECTORY = 0x02
FLAG_MULTI_EXTENT = 0x80


class Disc:
    def __init__(self, handle):
        self.handle = handle
        handle.seek(0, 2)
        size = handle.tell()
        if size % RAW_SECTOR:
            raise ValueError(f"Dateigröße {size} ist kein Vielfaches von {RAW_SECTOR}")
        self.sector_count = size // RAW_SECTOR

    def sector(self, lba):
        """Liefert (Nutzdaten, ist_form2) eines Sektors."""
        if not 0 <= lba < self.sector_count:
            raise ValueError(f"LBA {lba} liegt außerhalb des Images")
        self.handle.seek(lba * RAW_SECTOR)
        raw = self.handle.read(RAW_SECTOR)
        if raw[:12] != SYNC or raw[15] != 2:
            raise ValueError(f"LBA {lba}: kein gültiger Mode-2-Sektor")
        form2 = bool(raw[18] & SUBMODE_FORM2)
        length = FORM2_SIZE if form2 else FORM1_SIZE
        return raw[DATA_OFFSET:DATA_OFFSET + length], form2

    def extent(self, lba, size):
        """Liest `size` Byte Form-1-Daten ab `lba` (für Verzeichnisse)."""
        count = (size + FORM1_SIZE - 1) // FORM1_SIZE
        data = b"".join(self.sector(lba + i)[0][:FORM1_SIZE] for i in range(count))
        return data[:size]


def parse_record(record):
    """Zerlegt einen ISO9660 Directory Record."""
    name_len = record[32]
    return {
        "lba": struct.unpack_from("<I", record, 2)[0] + record[1],  # + XA-Länge
        "size": struct.unpack_from("<I", record, 10)[0],
        "flags": record[25],
        "name": record[33:33 + name_len],
    }


def walk(disc, lba, size, parent=Path(), seen=None):
    """Durchläuft den Verzeichnisbaum und liefert (relativer_pfad, record)."""
    seen = set() if seen is None else seen
    if lba in seen:
        return
    seen.add(lba)

    data = disc.extent(lba, size)
    offset = 0
    while offset < len(data):
        length = data[offset]
        if length == 0:  # Records überschreiten keine Sektorgrenze
            offset = (offset // FORM1_SIZE + 1) * FORM1_SIZE
            continue
        record = parse_record(data[offset:offset + length])
        offset += length

        if record["name"] in (b"\x00", b"\x01"):  # "." und ".."
            continue
        name = record["name"].decode("ascii").split(";")[0].rstrip(".")
        if name in ("", ".", "..") or any(c in name for c in '/\\:'):
            raise ValueError(f"Unsicherer Dateiname im Image: {name!r}")
        if record["flags"] & FLAG_MULTI_EXTENT:
            raise ValueError(f"Multi-Extent-Dateien werden nicht unterstützt: {name}")

        path = parent / name
        yield path, record
        if record["flags"] & FLAG_DIRECTORY:
            yield from walk(disc, record["lba"], record["size"], path, seen)


def extract_file(disc, record, target):
    """Schreibt eine Datei. Rückgabe: (geschriebene Bytes, Anzahl Form-2-Sektoren)."""
    # Die Verzeichnisgröße zählt immer in 2048-Byte-Blöcken, auch bei Form 2.
    remaining = record["size"]
    written = form2_sectors = 0
    with target.open("wb") as out:
        for i in range((remaining + FORM1_SIZE - 1) // FORM1_SIZE):
            data, form2 = disc.sector(record["lba"] + i)
            if form2:
                form2_sectors += 1
            else:
                data = data[:min(FORM1_SIZE, remaining)]
            out.write(data)
            written += len(data)
            remaining -= FORM1_SIZE
    return written, form2_sectors


def main():
    root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("image", nargs="?", type=Path, help=".bin-Datei (MODE2/2352)")
    parser.add_argument("-o", "--output", type=Path, default=root / "extracted")
    args = parser.parse_args()

    image = args.image
    if image is None:
        candidates = sorted(root.glob("*.bin"))
        if len(candidates) != 1:
            parser.error(f"{len(candidates)} .bin-Dateien gefunden, bitte Pfad angeben")
        image = candidates[0]

    with image.open("rb") as handle:
        disc = Disc(handle)
        pvd, _ = disc.sector(PVD_LBA)
        if pvd[:6] != b"\x01CD001":
            raise ValueError("Kein ISO9660 Primary Volume Descriptor bei LBA 16")

        print(f"Image:  {image.name} ({disc.sector_count} Sektoren)")
        print(f"System: {pvd[8:40].decode('ascii', 'replace').strip()}")
        print(f"Volume: {pvd[40:72].decode('ascii', 'replace').strip()}\n")

        root_record = parse_record(pvd[156:190])
        files = []
        args.output.mkdir(parents=True, exist_ok=True)
        for path, record in walk(disc, root_record["lba"], root_record["size"]):
            target = args.output / path
            if record["flags"] & FLAG_DIRECTORY:
                target.mkdir(parents=True, exist_ok=True)
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            written, form2 = extract_file(disc, record, target)
            files.append((path.as_posix(), record["lba"], written, form2))

    print(f"{'Größe (Byte)':>14}  {'LBA':>7}  Datei")
    for name, lba, size, form2 in sorted(files):
        note = f"  [{form2} Form-2-Sektoren]" if form2 else ""
        print(f"{size:>14,}  {lba:>7}  {name}{note}")
    total = sum(f[2] for f in files)
    print(f"\n{len(files)} Dateien, {total:,} Byte -> {args.output}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        sys.exit(f"Fehler: {error}")
