# Hospital Management System (C + SQLite)

A console-based hospital management application written in C with an embedded SQLite database.
SQLite is bundled in `src/`, so **no extra libraries need to be installed**.

## Features
- **Patients:** add, view, search (by ID or name), update, delete
- **Doctors:** add, view
- **Appointments:** validated booking (patient and doctor must exist), joined view
- **Billing:** add bills, view all, per-patient total
- **Pharmacy:** add medicine, view, update stock
- **Rooms:** assign, view occupancy, free a room
- **Sample data** loader for quick demos
- Login with 3-attempt limit (credentials via environment variables)

## Screenshots

| Main menu | Patient records |
|---|---|
| ![Main menu](screenshots/menu.png) | ![Patients](screenshots/patients.png) |

## Technical highlights
- Prepared statements for all user input (no SQL injection)
- Safe `fgets`-based input with validation (no buffer overflows)
- Foreign keys, `CHECK` constraints, `ON DELETE CASCADE`
- JOIN queries for readable reports

## Project structure
```
hospital-management/
├── src/
│   ├── main.c          # application code
│   ├── sqlite3.c/.h    # bundled SQLite amalgamation (public domain)
│   └── sqlite3ext.h
├── .vscode/            # build, run and debug configuration
├── Makefile            # Linux / macOS build
├── build.bat           # Windows build
├── LICENSE
└── README.md
```

## Run in VS Code

### Windows
1. Install the compiler: install [MSYS2](https://www.msys2.org/), open "MSYS2 UCRT64" and run
   `pacman -S mingw-w64-ucrt-x86_64-gcc`, then add `C:\msys64\ucrt64\bin` to your PATH. Restart VS Code.
2. Install the **C/C++** extension (VS Code will suggest it).
3. Open this folder (`File > Open Folder`).
4. Press **Ctrl+Shift+B** to build (the first build compiles SQLite and takes about a minute; later builds are fast).
5. In the terminal run: `.\hospital.exe`

### Linux / macOS
```bash
make          # build
./hospital    # run
```

### Debugging
Press **F5** (uses the "Debug Hospital System" configuration).

## Login
Default demo login: `admin` / `admin123`.
To set your own:
```bash
# Windows PowerShell
$env:HMS_USER="admin"; $env:HMS_PASS="mypassword"; .\hospital.exe
# Linux / macOS
HMS_USER=admin HMS_PASS=mypassword ./hospital
```
Choose menu option **19** to load sample data.

## Database
The file `hospital.db` is created automatically in the folder you run the program from.
Delete it to start fresh.

## Future improvements
- Hashed passwords and role-based access
- Billing linked to medicines and room charges
- CSV export of reports
- Unit tests, GUI or web front end

## License
MIT. SQLite is in the public domain.
