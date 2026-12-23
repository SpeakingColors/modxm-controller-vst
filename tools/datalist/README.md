How data/*.tsv was made from Yamaha's public "MODX M Data List" (En_B0). These are the working scripts, kept so the tables can be checked or redone for a newer list; the PDF itself is not in this repo.

1. `pdftotext -layout` turns the PDF into dl.txt
2. `ex.py` finds the tables, `gen.py` the address blocks and their sizes, `ex2.py`, `ex3.py`, `fxl2.py` the effects, `vt.py` the value tables, `nm.py` the names, `al.py` the 88 algorithm pictures
3. `mk.py` writes the tsv files, `fixdata.py` cleans the text

Check: `sh tests/run.sh` (all printed block sizes add up, every value makes a round trip).
