#!/usr/bin/env python3
"""Checks that your Sega Rally ROMs suit the Vulkan port (Revision B is needed).

Usage:   python3 check_rom.py FOLDER_OR_ZIP [more zips...]
Reads the zips without changing them. If every file is there it writes, in the
current folder, srally_revb.zip with only what is needed. It never goes online.
"""
import hashlib, os, sys, zipfile

FILES = [  # expected name, size, SHA-1
    ('epr-17888b.12', 524288, '9b293b430db14cfab35466d2f9a1e3f7e2df3143'),
    ('epr-17889b.13', 524288, '9868d2b79255120abfdb7f9c0930a607aeef5363'),
    ('mpr-17746.10', 2097152, 'f4ada8e5c906fc384bed1b96f09cdf313f89e825'),
    ('mpr-17747.11', 2097152, '5ba63a77e9fc70569af21d50b3171bc8ff4522b8'),
    ('mpr-17744.8', 2097152, '1d187cad375121a45348d640edd3cc7dce658d28'),
    ('mpr-17745.9', 2097152, 'ed2b3298aad6f4e52dc672a0168183e457564b43'),
    ('mpr-17884.6', 2097152, '81d927b8c4f9d0c4c5e29d676b30f30f83751fdc'),
    ('mpr-17885.7', 2097152, '9449ac8f8f9ce8d8e536b05a91e46841fed7f2d0'),
    ('epr-17890a.30', 262144, '3635333d36463b6fab25560ed918e05138f964dc'),
    ('mpr-17756.31', 2097152, '1f1ee3f19a6bcf57bc5a1c7dd64ee83f8b81f084'),
    ('mpr-17757.32', 2097152, '1d3a0e441d150ada0535a9d50e2f69dd4b99c584'),
    ('mpr-17886.36', 2097152, '103c4838b27378c834c08d29d6fb6ba95e7f9d03'),
    ('mpr-17887.37', 2097152, 'a85f05160b060d9d4a431aaa73cfc03f24214fb9'),
    ('opr-14742a.45', 131072, 'f46429fffcee17d056f56d5fe035a33f1fd6c27e'),
    ('opr-14743a.46', 131072, '5b9f1fc47caf21e061e930c0d72804e4ec8c7bca'),
    ('mpr-17754.28', 2097152, 'c0a9b690523a529e4015e9af10dc3fb2a1726f08'),
    ('mpr-17755.29', 2097152, 'e60803ae951489fe47d66731d15c32249ca547b4'),
    ('mpr-17748.16', 2097152, '283cc49bfb6c6381a7ead9273fd097dca5b981b6'),
    ('mpr-17750.20', 2097152, '4d470e71df61298282c356814e2d151fda323fb6'),
    ('mpr-17749.17', 2097152, '704175c8b29e4c989afcb7be42e7e0e096740eaf'),
    ('mpr-17751.21', 2097152, '601542149d33ca52a47536b4b0af47bf1fd87eb2'),
    ('mpr-17753.25', 2097152, 'dd5fd3c9592360d3e95623ac2491e6faabe9dbcb'),
    ('mpr-17752.24', 2097152, '1d342f87d1af1e5438d1ae818b1b14268e765897'),
    ('mpr-16310.15', 524288, '0ad5b49774172743e2708b7ca4c061acfe10957a'),
    ('mpr-16311.16', 524288, '88c2f6c2dbfd0c1b39a7bf15c74455fb68c7274e'),
    ('mpr-16312.14', 524288, 'c6a37856b97f5bc4996cb6b66209f47af392cc38'),
]
OUT = "srally_revb.zip"

def main(args):
    if not args:
        print(__doc__); return 2
    zips = []
    for a in args:
        if os.path.isdir(a):
            zips += [os.path.join(a, f) for f in sorted(os.listdir(a))
                     if f.lower().endswith(".zip") and f != OUT
                     and any(k in f.lower() for k in ("srally", "segabill"))]
        elif os.path.isfile(a):
            zips.append(a)
        else:
            print("Not found:", a)
    if not zips:
        print("No Sega Rally zip found."); return 2
    sizes = {s for _, s, _ in FILES}
    found = {}
    for z in zips:
        print("Reading", z)
        try:
            with zipfile.ZipFile(z) as f:
                for i in f.infolist():
                    if i.file_size in sizes:
                        data = f.read(i)
                        found.setdefault(hashlib.sha1(data).hexdigest(), data)
        except (zipfile.BadZipFile, RuntimeError, NotImplementedError, OSError) as e:
            print("  unreadable:", e)
    missing = [n for n, _, h in FILES if h not in found]
    print("\nGood files: %d of %d" % (len(FILES) - len(missing), len(FILES)))
    if missing:
        print("Missing, or from another revision:")
        for n in missing:
            print("  -", n)
        if {"epr-17888b.12", "epr-17889b.13"} & set(missing):
            print("\nThe Revision B program is missing (srallycb in MAME).")
        return 1
    if os.path.exists(OUT):
        print(OUT, "already exists: left alone."); return 0
    with zipfile.ZipFile(OUT, "w", zipfile.ZIP_DEFLATED) as o:
        for n, _, h in FILES:
            o.writestr(n, found[h])
    print("ALL GOOD. Created", os.path.abspath(OUT))
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
