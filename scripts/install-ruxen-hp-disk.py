#!/usr/bin/env python3
"""Guarded deployment of a fully qualified raw Ruxen image to Russel's one external disk."""
import argparse
import errno
import hashlib
import os
import plistlib
import re
import stat
import struct
import subprocess as sp
import time
import uuid
import zlib
from pathlib import Path

DISKUTIL = "/usr/sbin/diskutil"
SIZE = 250059350016
SECTOR = 512
CHUNK = 8 * 1024 * 1024
INITIAL_VOLUME = "16D4D132-C282-308B-99B3-9BEA8E952608"
INITIAL_PART = "E697EA07-411E-4774-9B17-4CC9F8864A10"

def info(value):
    return plistlib.loads(sp.check_output([DISKUTIL, "info", "-plist", value]))

def verify_target(part):
    details = info(part)
    if details.get("VolumeUUID") != INITIAL_VOLUME or details.get("DiskUUID") != INITIAL_PART:
        raise RuntimeError("Les UUID du volume RuxenOS ne correspondent pas.")
    if details.get("Internal") is not False or details.get("VolumeName") != "RuxenOS":
        raise RuntimeError("Le volume RuxenOS externe n’est pas reconnu.")
    whole = details.get("ParentWholeDisk", "")
    if not re.fullmatch(r"disk[0-9]+", whole) or details.get("DeviceIdentifier") != whole + "s2":
        raise RuntimeError("Partition cible inattendue.")
    disk = info("/dev/" + whole)
    expected = dict(DeviceIdentifier=whole, WholeDisk=True, Internal=False, OSInternalMedia=False,
                    BusProtocol="USB", VirtualOrPhysical="Physical", MediaName="ASMT105x",
                    TotalSize=SIZE, DeviceBlockSize=SECTOR)
    if any(disk.get(k) != v for k, v in expected.items()):
        raise RuntimeError("Identité du disque entier externe non conforme.")
    return whole

def gpt(fd):
    header = os.pread(fd, SECTOR, SECTOR)
    if len(header) != SECTOR or not header.startswith(b"EFI PART"):
        raise RuntimeError("GPT primaire absente.")
    length, crc = struct.unpack_from("<II", header, 12)
    if not 92 <= length <= SECTOR:
        raise RuntimeError("Taille d’en-tête GPT invalide.")
    if zlib.crc32(header[:16] + b"\0"*4 + header[20:length]) != crc:
        raise RuntimeError("Somme GPT primaire invalide.")
    current, alternate = struct.unpack_from("<QQ", header, 24)
    start, count, entrysize, table_crc = struct.unpack_from("<QIII", header, 72)
    if (current != 1 or alternate != SIZE//SECTOR-1 or not 2 <= start <= 64
            or not 4 <= count <= 256 or entrysize != 128):
        raise RuntimeError("Géométrie GPT inattendue.")
    fullsize = count * entrysize
    table = os.pread(fd, (fullsize+SECTOR-1)//SECTOR*SECTOR, start*SECTOR)[:fullsize]
    if len(table) != fullsize or zlib.crc32(table) != table_crc:
        raise RuntimeError("Somme de la table des partitions GPT invalide.")
    return [str(uuid.UUID(bytes_le=table[i+16:i+32])).upper() for i in range(0, 4*entrysize, entrysize)]

def progress(stage, size_done, before):
    now = time.monotonic()
    if size_done == SIZE or now-before >= 15:
        print(f"{stage} : {100*size_done/SIZE:.1f} %", flush=True)
        return now
    return before

def validate_image(fd):
    st = os.fstat(fd)
    if not stat.S_ISREG(st.st_mode) or st.st_size != SIZE or st.st_nlink != 1:
        raise RuntimeError("L’image doit être un fichier RAW local à la taille exacte.")
    guids = gpt(fd)
    if len(set(guids)) != 4 or any(g in {INITIAL_PART, "00000000-0000-0000-0000-000000000000"} for g in guids):
        raise RuntimeError("Les quatre nouvelles partitions ne sont pas reconnues.")
    return guids

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Contrôler le disque sans démonter ni écrire.")
    parser.add_argument("--write", action="store_true")
    parser.add_argument("--image", type=Path)
    a = parser.parse_args()
    if a.check and not a.write and not a.image:
        print(f"Cible vérifiée en lecture seule : /dev/{verify_target('/Volumes/RuxenOS')} (RuxenOS externe, 250,1 Go).")
        return
    if not a.write or not a.image or a.check or os.geteuid() != 0:
        parser.error("L’écriture nécessite une image validée et l’authentification locale sudo.")
    with os.fdopen(os.open(a.image, os.O_RDONLY | os.O_NOFOLLOW), "rb") as image:
        new_guids = validate_image(image.fileno())
        target = verify_target("/Volumes/RuxenOS")
        raw = Path("/dev/r" + target)
        if not stat.S_ISCHR(raw.lstat().st_mode):
            raise RuntimeError("Périphérique brut absent.")
        print(f"Installation sur RuxenOS externe 250,1 Go ({target}). Ne pas débrancher.", flush=True)
        sp.run([DISKUTIL, "unmountDisk", "/dev/" + target], check=True)
        if verify_target("/dev/" + target + "s2") != target:
            raise RuntimeError("Le disque a changé après démontage.")
        fd = os.open(raw, os.O_RDWR | os.O_NOFOLLOW)
        try:
            if not stat.S_ISCHR(os.fstat(fd).st_mode) or gpt(fd)[1] != INITIAL_PART:
                raise RuntimeError("L’UUID GPT réel du disque ne correspond pas. Aucune écriture.")
            written = 0
            before = time.monotonic()
            src_digest = hashlib.sha256()
            while written < SIZE:
                chunk = image.read(min(CHUNK, SIZE-written))
                if not chunk or len(chunk) % SECTOR:
                    raise RuntimeError("Lecture de l’image incomplète.")
                src_digest.update(chunk)
                view = memoryview(chunk)
                while view:
                    n = os.write(fd, view)
                    if n <= 0 or n % SECTOR:
                        raise RuntimeError("Écriture du disque incomplète.")
                    view = view[n:]
                    written += n
                before = progress("Écriture", written, before)
            try:
                os.fsync(fd)
            except OSError as exc:
                if exc.errno not in (errno.EINVAL, errno.ENOTSUP):
                    raise
                os.sync()
            if gpt(fd) != new_guids:
                raise RuntimeError("GPT après écriture non conforme.")
            os.lseek(fd, 0, os.SEEK_SET)
            dst_digest = hashlib.sha256()
            read = 0
            before = time.monotonic()
            while read < SIZE:
                chunk = os.read(fd, min(CHUNK, SIZE-read))
                if not chunk:
                    raise RuntimeError("Lecture de retour incomplète.")
                dst_digest.update(chunk)
                read += len(chunk)
                before = progress("Vérification après écriture", read, before)
            if src_digest.digest() != dst_digest.digest():
                raise RuntimeError("SHA-256 du disque différent de l’image.")
            print("RUXEN_PHYSICAL_VERIFIED " + dst_digest.hexdigest(), flush=True)
        finally:
            os.close(fd)
        sp.run([DISKUTIL, "eject", "/dev/" + target], check=True)
        print("Disque éjecté. Vous pouvez le brancher au HP.", flush=True)

if __name__ == "__main__":
    main()
