#!/usr/bin/env python3
"""Entpackt die PACK-Archive des Spiels nach extracted_pak/<pak_name>/.

Format (Little Endian, siehe ANALYSIS.md Abschnitt 6.1):
    Header:       "PACK", u32 Tabellen-Offset, u32 Anzahl
    Dateitabelle: je 64 Byte: char[52] Name, u32 Offset, u32 Größe, u32 Größe

Aufruf:
    python tools/unpack_pak.py [archiv.pak ...] [-o extracted_pak]
"""

import argparse
import struct
import sys
from pathlib import Path, PurePosixPath

HEADER = struct.Struct("<4sII")
ENTRY = struct.Struct("<52sIII")


def read_entries(handle, size):
    """Liest die Dateitabelle und prüft sie gegen die Archivgröße."""
    magic, table, count = HEADER.unpack(handle.read(HEADER.size))
    if magic != b"PACK":
        raise ValueError("keine PACK-Signatur")
    if table < HEADER.size or table + count * ENTRY.size > size:
        raise ValueError("Dateitabelle liegt außerhalb des Archivs")

    handle.seek(table)
    entries = []
    for _ in range(count):
        raw_name, offset, length, length2 = ENTRY.unpack(handle.read(ENTRY.size))
        name = raw_name.split(b"\0")[0].decode("ascii")
        if length != length2:
            raise ValueError(f"{name}: widersprüchliche Größenangaben")
        if offset < HEADER.size or offset + length > table:
            raise ValueError(f"{name}: Daten liegen außerhalb des Datenbereichs")
        entries.append((name, offset, length))
    return entries


def safe_path(root, name):
    """Bildet den Archivnamen auf einen Pfad unterhalb von `root` ab."""
    parts = PurePosixPath(name.replace("\\", "/")).parts
    if not parts or any(p in ("..", "/") or ":" in p for p in parts):
        raise ValueError(f"unsicherer Dateiname im Archiv: {name!r}")
    return root.joinpath(*parts)


def unpack(archive, output):
    """Entpackt ein Archiv. Rückgabe: (Dateien, Byte, Duplikate)."""
    target_root = output / archive.stem.lower()
    with archive.open("rb") as handle:
        entries = read_entries(handle, archive.stat().st_size)
        seen = set()
        size = duplicates = 0
        for name, offset, length in entries:
            target = safe_path(target_root, name)
            key = str(target).lower()
            handle.seek(offset)
            data = handle.read(length)
            if len(data) != length:
                raise ValueError(f"{name}: Archiv ist abgeschnitten")
            # Manche Archive führen denselben Eintrag zweimal (bytegleich).
            if key in seen:
                if target.read_bytes() != data:
                    raise ValueError(f"{name}: doppelter Name mit abweichendem Inhalt")
                duplicates += 1
                continue
            seen.add(key)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            size += length
    return len(seen), size, duplicates


def main():
    root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("archives", nargs="*", type=Path, help="Standard: extracted/DATA/*.PAK")
    parser.add_argument("-o", "--output", type=Path, default=root / "extracted_pak")
    args = parser.parse_args()

    archives = args.archives or sorted((root / "extracted" / "DATA").glob("*.PAK"))
    if not archives:
        parser.error("keine Archive gefunden, zuerst tools/extract_cd.py ausführen")

    total_files = total_bytes = total_duplicates = 0
    for archive in archives:
        try:
            files, size, duplicates = unpack(archive, args.output)
        except (ValueError, struct.error) as error:
            raise ValueError(f"{archive.name}: {error}") from error
        total_files += files
        total_bytes += size
        total_duplicates += duplicates
        print(f"{archive.name:<14} {files:>5} Dateien  {size:>12,} Byte  {duplicates} Duplikate")
    print(f"\n{len(archives)} Archive, {total_files} Dateien, {total_bytes:,} Byte, "
          f"{total_duplicates} doppelte Einträge -> {args.output}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        sys.exit(f"Fehler: {error}")
