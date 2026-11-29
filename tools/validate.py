#!/usr/bin/env python3
"""Validate a .xlsx produced by xlsxgen: ZIP integrity + required parts."""
import sys, zipfile, xml.etree.ElementTree as ET

path = sys.argv[1] if len(sys.argv) > 1 else "output.xlsx"
z = zipfile.ZipFile(path)
names = z.namelist()
ok = True

if z.testzip() is not None:
    print("FAIL: ZIP CRC error"); ok = False

required = ["[Content_Types].xml", "_rels/.rels",
            "xl/workbook.xml", "xl/_rels/workbook.xml.rels",
            "xl/styles.xml"]
for r in required:
    if r not in names:
        print("FAIL: missing", r); ok = False

# workbook sheets must have matching sheet parts
wb = ET.fromstring(z.read("xl/workbook.xml").decode())
ns = "{http://schemas.openxmlformats.org/spreadsheetml/2006/main}"
sheets = wb.findall(ns + "sheets/" + ns + "sheet")
sheet_parts = [n for n in names if n.startswith("xl/worksheets/sheet") and n.endswith(".xml")]
if len(sheets) != len(sheet_parts):
    print("FAIL: workbook sheets != sheet parts", len(sheets), len(sheet_parts)); ok = False

# XML well-formedness
for n in names:
    if not (n.endswith(".xml") or n.endswith(".rels")): continue
    try:
        ET.fromstring(z.read(n).decode("utf-8"))
    except Exception as e:
        print("FAIL: bad XML", n, e); ok = False

print("RESULT:", "ALL CHECKS PASSED" if ok else "FAILURES")
sys.exit(0 if ok else 1)
