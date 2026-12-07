# ZBooks (v1.0 feature set)

Tally-style accounting for India in C++ / Qt 6 Widgets, with encrypted multi-file company data.

## Build
Requirements: Qt 6 (Widgets), CMake 3.21+, a C++17 compiler, SQLCipher.
- Ubuntu/Debian: `sudo apt install qt6-base-dev libsqlcipher-dev pkg-config cmake ninja-build`
- macOS: `brew install qt sqlcipher pkg-config cmake`
- Windows: `vcpkg install sqlcipher`, then pass the vcpkg toolchain file to CMake

    cmake -S . -B build -G Ninja
    cmake --build build
    ctest --test-dir build --output-on-failure     # core + storage tests
    ./build/zbooks

## Using it
Gateway: Up/Down + Enter | Esc back (quit prompt on Gateway) | Ctrl+Q quit
Company:  Create (password, min 6 chars; it cannot be recovered!), Select, Backup
Masters:  Create ledger | Alter (pick a ledger; Alt+D deletes if it has no transactions) | Chart of Accounts
Vouchers: F4 Contra, F5 Payment, F6 Receipt, F7 Journal, F8 Sales, F9 Purchase
          Enter = next field | Ctrl+A save | Alt+C new ledger | Alt+D delete (alteration) | Esc leave
          Dates: 5 = 5th of this month, 5-2 = 5 Feb in the current financial year, 5-2-27 = full date
Sales/Purchase: pick party, then item ledgers with taxable amounts. GST lines are added automatically from the
          rate on each Sales/Purchase ledger (set the rate when creating the ledger); choose "Within state"
          (CGST+SGST) or "Other state" (IGST) in the Supply box.
Reports:  Day Book, Balance Sheet, Profit & Loss, Trial Balance, GST Summary, TDS Summary
          Enter drills down (report -> group -> ledger -> voucher, which opens for alteration)
          F2 changes the period | Alt+E exports the screen to PDF or CSV (opens in Excel)

## Company folder (everything is encrypted with the company password)
    MyCompany/
      company.zmeta        encrypted manifest: file list + checksums
      masters.zdb          groups and ledgers
      vouch_2026-27.zdb    vouchers, one file per financial year (Apr-Mar), created on first use
      attach/
      backup/<time>/       automatic copy made before any upgrade

## Safety design
- AES-256 (SQLCipher) on every file, including the manifest. Wrong password -> clear error, nothing opens.
- Every write is one transaction. The manifest is flagged "dirty" around each write and checksums refreshed
  after it: a changed file that is not flagged = tamper/damage error; flagged = integrity check, then self-repair.
- Upgrades: numbered steps in MastersSchema.cpp / VouchersSchema.cpp, each its own transaction, folder
  auto-backup first. To change the schema later ADD a step; never edit an old one.
  (v2 added GST/TDS fields and the six duty ledgers; companies from older builds upgrade automatically,
  including their old plain-JSON manifest.)
- Money is integer paise (never floating point). GST rounding is half-up, per line.
- Backup: Gateway -> Backup Company copies the encrypted folder. Restore = Select Company on that folder.

## Layout
src/ui       screens, theme, report screens, voucher entry
src/core     models, money (Indian grouping), GST/PAN/GSTIN maths, voucher rules, report engine (Books/Reports)
src/storage  Db (SQLCipher), ManifestStore, CompanySession, schemas/migrations, repositories
tests        storage_test: encryption, wrong password, tamper, crash recovery, migrations, reports, GST, TDS, backup

## Known limits
- No inventory (stock items), so Balance Sheet / P&L have no closing stock. Stock-in-Hand is just a ledger.
- GST: Sales/Purchase only (no credit/debit notes, no GSTR return files, no HSN/e-invoice). Supply type is chosen
  by hand; GSTIN/PAN are validated and stored on party ledgers but not yet used to decide the supply type.
- TDS: ledgers with section and rate, entered in Payment vouchers by hand, plus a summary. No automatic deduction,
  no challan/return (26Q) files.
- No password recovery. No multi-user access. Only tested on Linux, with simulated keystrokes.

## Windows installer
Easiest: push the project to a GitHub repository, open the Actions tab, run "Build Windows installer", and download
ZBooks-Setup.exe from the run's Artifacts. Or on your own PC: see installer/build-installer.bat.
The installer is unsigned, so Windows SmartScreen may show "Windows protected your PC": More info -> Run anyway.
