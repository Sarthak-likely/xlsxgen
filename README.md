# xlsxgen — generate valid .xlsx from a tiny DSL

A single-file C program that compiles a small DSL into a valid Excel `.xlsx`
(spreadsheet). It is **self-contained**: the minimal ZIP writer and string
builder are vendored here (`core_zip.c/h`, `core_build.c/h`).

## Build
```
make
```
(or `cc -std=gnu11 -O2 -Wall -Wextra -o xlsxgen xlsxgen.c core_zip.c core_build.c`).

## Run
```
./xlsxgen demo.xlsxbuild output.xlsx
```

## Language
- `sheet "name"` — start a worksheet (name)
- `cell R C value` — a cell (numbers are numeric, quoted strings are text)
- `formula R C =SUM(...)` — a cell formula (recalculated by the reader)
- `header R C "text"` — a header-style cell (text)
- `#` comments; quoted strings may contain spaces

Open `output.xlsx` in Microsoft Excel or LibreOffice Calc.
