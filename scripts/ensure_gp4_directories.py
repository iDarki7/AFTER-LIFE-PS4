#!/usr/bin/env python3
"""Ensure every GP4 file target has an explicit directory in its PFS rootdir."""
import sys
import xml.etree.ElementTree as ET


def main(path):
    tree = ET.parse(path)
    project = tree.getroot()
    files = project.find("files")
    rootdir = project.find("rootdir")
    if files is None or rootdir is None:
        raise SystemExit("GP4 is missing <files> or <rootdir>")

    created = 0
    for entry in files.findall("file"):
        target = entry.get("targ_path", "")
        directory_parts = [part for part in target.split("/")[:-1] if part]
        parent = rootdir
        for part in directory_parts:
            child = next((node for node in parent.findall("dir")
                          if node.get("targ_name") == part), None)
            if child is None:
                child = ET.SubElement(parent, "dir", {"targ_name": part})
                created += 1
            parent = child

    tree.write(path, encoding="utf-8", xml_declaration=True)
    print("GP4 directory tree verified; added", created, "missing directory nodes")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: ensure_gp4_directories.py Project.gp4")
    main(sys.argv[1])
