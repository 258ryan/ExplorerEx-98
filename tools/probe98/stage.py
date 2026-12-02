#!/usr/bin/env python3
"""Copy your Windows 98 shell files under new names and point them at each other.

Windows always supplies its own copy of libraries such as SHELL32.DLL, so the 98
ones need different names. Only the names in each copy's import table change.

usage: stage.py FOLDER_WITH_98_FILES OUTPUT_FOLDER
"""
import os, re, struct, sys

NAMES = {"SHLWAPI.DLL": "SHLW98.DLL", "COMCTL32.DLL": "COMC98.DLL", "SHELL32.DLL": "SHEL98.DLL",
         "SHDOCVW.DLL": "SHDV98.DLL", "BROWSEUI.DLL": "BRUI98.DLL", "EXPLORER.EXE": "EXPL98.EXE"}

# The libraries that need stand-ins for Windows 9x functions
SHIMMED = {"COMCTL32.DLL": {"KERNEL32.DLL": "KRNL98.DLL", "GDI32.DLL": "GDI98.DLL"},
           "SHELL32.DLL": {"KERNEL32.DLL": "KRNL98.DLL"}, "EXPLORER.EXE": {"KERNEL32.DLL": "KRNL98.DLL"}}

# Copied under their own names when present: text and extra parts, loaded by name
EXTRAS = ["BROWSELC.DLL", "SHDOCLC.DLL", "SHDOC401.DLL"]

def rename_strings(data):
    """Point LoadLibrary("shell32.dll") and the like at the renamed copies too."""
    count = 0
    for original, new in NAMES.items():
        if not original.endswith(".DLL"):
            continue
        for width in ("ascii", "utf-16-le"):
            old, replacement = (original + "\0").encode(width), (new + "\0").encode(width)
            zero = "\0".encode(width)
            for match in list(re.finditer(re.escape(old), bytes(data), re.IGNORECASE)):
                start = match.start()
                if data[start - len(zero):start] == zero:  # a whole string, not part of one
                    data[start:start + len(old)] = replacement.ljust(len(old), b"\0")
                    count += 1
    return count

def retarget(data, names):
    data = bytearray(data)
    pe = struct.unpack_from("<I", data, 0x3c)[0]
    count, optional = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
    sections = [struct.unpack_from("<IIII", data, pe + 24 + optional + i * 40 + 8) for i in range(count)]
    def offset(rva):
        for size, address, raw_size, raw in sections:
            if address <= rva < address + max(size, raw_size):
                return raw + rva - address
        return rva  # inside the headers
    directories = pe + 24 + 96
    struct.pack_into("<II", data, directories + 11 * 8, 0, 0)  # drop bound imports
    table = struct.unpack_from("<I", data, directories + 8)[0]
    entry = offset(table)
    changed = []
    while table and (name_rva := struct.unpack_from("<I", data, entry + 12)[0]):  # text-only files have none
        start = offset(name_rva)
        old = bytes(data[start:data.index(0, start)])
        new = names.get(old.decode("latin-1").upper())
        if new:
            assert len(new) <= len(old)
            data[start:start + len(old)] = new.encode().ljust(len(old), b"\0")
            struct.pack_into("<II", data, entry + 4, 0, 0)  # not bound
            changed.append(new)
        entry += 20
    # Windows 9x shared some writable sections among all programs. Here a copy
    # left running would hand its pointers to the next one, which then crashes.
    for i in range(count):
        at = pe + 24 + optional + i * 40 + 36
        flags = struct.unpack_from("<I", data, at)[0]
        if flags & 0x10000000:  # IMAGE_SCN_MEM_SHARED
            struct.pack_into("<I", data, at, flags & ~0x10000000)
            changed.append("a section made private")
    strings = rename_strings(data)
    if strings:
        changed.append(f"{strings} names used at run time")
    return bytes(data), changed

source, output = sys.argv[1:3]
os.makedirs(output, exist_ok=True)
available = {name.upper(): os.path.join(source, name) for name in os.listdir(source)}
for original, new in NAMES.items():
    if original not in available:
        sys.exit(f"{original} is not in {source}")
    data, changed = retarget(open(available[original], "rb").read(), {**NAMES, **SHIMMED.get(original, {})})
    open(os.path.join(output, new), "wb").write(data)
    print(f"{original} -> {new}; now imports {', '.join(changed) or 'no renamed libraries'}")
for extra in EXTRAS:
    if extra in available:
        data, changed = retarget(open(available[extra], "rb").read(), NAMES)
        open(os.path.join(output, extra), "wb").write(data)
        print(f"{extra} copied; {', '.join(changed) or 'unchanged'}")
