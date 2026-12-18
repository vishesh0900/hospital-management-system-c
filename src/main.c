/*
 * Hospital Management System (C + SQLite)
 * Console application: patients, doctors, appointments, billing,
 * pharmacy stock and room allocation.
 *
 * Build:  see README.md (build.bat on Windows, make on Linux/macOS)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "sqlite3.h"

#define DB_FILE "hospital.db"

static sqlite3 *db;

/* ================= INPUT HELPERS ================= */

static void shutdownAndExit(int code)
{
    if (db) sqlite3_close(db);
    exit(code);
}

/* Reads one line safely (no overflow), trims newline, discards excess input. */
static void readLine(const char *prompt, char *buf, size_t n)
{
    for (;;) {
        printf("%s", prompt);
        if (!fgets(buf, (int)n, stdin)) {
            printf("\nInput closed. Exiting.\n");
            shutdownAndExit(0);
        }
        size_t len = strcspn(buf, "\n");
        if (buf[len] != '\n') {               /* line was longer than buffer */
            int c;
            while ((c = getchar()) != '\n' && c != EOF) {}
        }
        buf[len] = '\0';
        /* trim leading/trailing spaces */
        char *s = buf;
        while (isspace((unsigned char)*s)) s++;
        size_t l = strlen(s);
        while (l > 0 && isspace((unsigned char)s[l - 1])) s[--l] = '\0';
        if (s != buf) memmove(buf, s, l + 1);
        if (l > 0) return;
        printf("  Value cannot be empty.\n");
    }
}

static int readInt(const char *prompt, int min, int max)
{
    char buf[32];
    for (;;) {
        readLine(prompt, buf, sizeof buf);
        char *end;
        long v = strtol(buf, &end, 10);
        if (*end == '\0' && v >= min && v <= max) return (int)v;
        printf("  Enter a whole number between %d and %d.\n", min, max);
    }
}

static double readMoney(const char *prompt)
{
    char buf[32];
    for (;;) {
        readLine(prompt, buf, sizeof buf);
        char *end;
        double v = strtod(buf, &end);
        if (*end == '\0' && v >= 0 && v < 1e9) return v;
        printf("  Enter a valid non-negative amount.\n");
    }
}

static void readDate(const char *prompt, char *out, size_t n)
{
    for (;;) {
        readLine(prompt, out, n);
        int y, m, d;
        char extra;
        if (sscanf(out, "%4d-%2d-%2d%c", &y, &m, &d, &extra) == 3 &&
            strlen(out) == 10 && y >= 2000 && m >= 1 && m <= 12 && d >= 1 && d <= 31)
            return;
        printf("  Use format YYYY-MM-DD.\n");
    }
}

/* ================= DATABASE HELPERS ================= */

static int runSQL(const char *sql)
{
    char *err = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &err) != SQLITE_OK) {
        fprintf(stderr, "SQL Error: %s\n", err);
        sqlite3_free(err);
        return 0;
    }
    return 1;
}

static sqlite3_stmt *prepare(const char *sql)
{
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK) {
        fprintf(stderr, "SQL Error: %s\n", sqlite3_errmsg(db));
        return NULL;
    }
    return st;
}

/* Runs a write statement and reports result. Always finalizes. */
static int finishWrite(sqlite3_stmt *st, const char *okMsg, const char *noRowMsg)
{
    int rc = sqlite3_step(st);
    int ok = 0;
    if (rc == SQLITE_DONE) {
        if (noRowMsg && sqlite3_changes(db) == 0) printf("%s\n", noRowMsg);
        else { printf("%s\n", okMsg); ok = 1; }
    } else if (rc == SQLITE_CONSTRAINT) {
        printf("Rejected: %s\n", sqlite3_errmsg(db));
    } else {
        fprintf(stderr, "SQL Error: %s\n", sqlite3_errmsg(db));
    }
    sqlite3_finalize(st);
    return ok;
}

/* Prints every row of a SELECT using the real column names. Finalizes. */
static void printRows(sqlite3_stmt *st)
{
    if (!st) return;
    int cols = sqlite3_column_count(st), rows = 0;
    while (sqlite3_step(st) == SQLITE_ROW) {
        rows++;
        printf("\n");
        for (int i = 0; i < cols; i++) {
            const unsigned char *v = sqlite3_column_text(st, i);
            printf("  %-14s: %s\n", sqlite3_column_name(st, i), v ? (const char *)v : "-");
        }
    }
    if (rows == 0) printf("  No records found.\n");
    sqlite3_finalize(st);
}

static int existsById(const char *sql, int id)
{
    sqlite3_stmt *st = prepare(sql);
    if (!st) return 0;
    sqlite3_bind_int(st, 1, id);
    int found = (sqlite3_step(st) == SQLITE_ROW);
    sqlite3_finalize(st);
    return found;
}

static int patientExists(int id) { return existsById("SELECT 1 FROM patient WHERE id=?;", id); }
static int doctorExists(int id)  { return existsById("SELECT 1 FROM doctor WHERE id=?;", id); }

static void createTables(void)
{
    runSQL("PRAGMA foreign_keys = ON;");
    runSQL("CREATE TABLE IF NOT EXISTS patient("
           "id INTEGER PRIMARY KEY, name TEXT NOT NULL,"
           "age INTEGER CHECK(age BETWEEN 0 AND 150), disease TEXT);");
    runSQL("CREATE TABLE IF NOT EXISTS doctor("
           "id INTEGER PRIMARY KEY, name TEXT NOT NULL, specialization TEXT);");
    runSQL("CREATE TABLE IF NOT EXISTS appointment("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "pid INTEGER NOT NULL REFERENCES patient(id) ON DELETE CASCADE,"
           "did INTEGER NOT NULL REFERENCES doctor(id) ON DELETE CASCADE,"
           "date TEXT NOT NULL);");
    runSQL("CREATE TABLE IF NOT EXISTS bill("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "pid INTEGER NOT NULL REFERENCES patient(id) ON DELETE CASCADE,"
           "amount REAL NOT NULL CHECK(amount >= 0));");
    runSQL("CREATE TABLE IF NOT EXISTS medicine("
           "id INTEGER PRIMARY KEY, name TEXT NOT NULL,"
           "qty INTEGER NOT NULL CHECK(qty >= 0), price REAL NOT NULL CHECK(price >= 0));");
    runSQL("CREATE TABLE IF NOT EXISTS room("
           "roomNo INTEGER PRIMARY KEY,"
           "pid INTEGER REFERENCES patient(id) ON DELETE SET NULL, type TEXT NOT NULL);");
}

/* ================= LOGIN ================= */
/* Credentials come from HMS_USER / HMS_PASS. Falls back to a demo login. */

static void login(void)
{
    const char *eu = getenv("HMS_USER"), *ep = getenv("HMS_PASS");
    const char *user = eu ? eu : "admin";
    const char *pass = ep ? ep : "admin123";
    if (!eu || !ep)
        printf("[Notice] Using demo credentials. Set HMS_USER and HMS_PASS for real use.\n");

    for (int tries = 3; tries > 0; tries--) {
        char u[40], p[40];
        printf("\n===== LOGIN =====\n");
        readLine("Username: ", u, sizeof u);
        readLine("Password: ", p, sizeof p);
        if (strcmp(u, user) == 0 && strcmp(p, pass) == 0) {
            printf("Login successful.\n");
            return;
        }
        printf("Invalid login. %d attempt(s) left.\n", tries - 1);
    }
    printf("Too many failed attempts.\n");
    shutdownAndExit(1);
}

/* ================= PATIENTS ================= */

static void addPatient(void)
{
    char name[50], disease[50];
    int id = readInt("ID: ", 1, 2000000000);
    readLine("Name: ", name, sizeof name);
    int age = readInt("Age: ", 0, 150);
    readLine("Disease: ", disease, sizeof disease);

    sqlite3_stmt *st = prepare("INSERT INTO patient(id,name,age,disease) VALUES(?,?,?,?);");
    if (!st) return;
    sqlite3_bind_int(st, 1, id);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 3, age);
    sqlite3_bind_text(st, 4, disease, -1, SQLITE_TRANSIENT);
    finishWrite(st, "Patient added.", NULL);
}

static void viewPatients(void)
{
    printf("\n--- Patients ---\n");
    printRows(prepare("SELECT id, name, age, disease FROM patient ORDER BY id;"));
}

static void searchPatient(void)
{
    char term[50], like[60];
    readLine("Search by ID or name: ", term, sizeof term);
    snprintf(like, sizeof like, "%%%s%%", term);

    sqlite3_stmt *st = prepare(
        "SELECT id, name, age, disease FROM patient "
        "WHERE CAST(id AS TEXT)=? OR name LIKE ? ORDER BY id;");
    if (!st) return;
    sqlite3_bind_text(st, 1, term, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, like, -1, SQLITE_TRANSIENT);
    printRows(st);
}

static void updatePatient(void)
{
    char name[50], disease[50];
    int id = readInt("Patient ID to update: ", 1, 2000000000);
    if (!patientExists(id)) { printf("No patient with ID %d.\n", id); return; }
    readLine("New name: ", name, sizeof name);
    int age = readInt("New age: ", 0, 150);
    readLine("New disease: ", disease, sizeof disease);

    sqlite3_stmt *st = prepare("UPDATE patient SET name=?, age=?, disease=? WHERE id=?;");
    if (!st) return;
    sqlite3_bind_text(st, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 2, age);
    sqlite3_bind_text(st, 3, disease, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 4, id);
    finishWrite(st, "Patient updated.", "No patient updated.");
}

static void deletePatient(void)
{
    int id = readInt("Patient ID to delete: ", 1, 2000000000);
    char c[8];
    readLine("This also deletes their appointments and bills. Type YES to confirm: ", c, sizeof c);
    if (strcmp(c, "YES") != 0) { printf("Cancelled.\n"); return; }

    sqlite3_stmt *st = prepare("DELETE FROM patient WHERE id=?;");
    if (!st) return;
    sqlite3_bind_int(st, 1, id);
    finishWrite(st, "Patient deleted.", "No patient with that ID.");
}

/* ================= DOCTORS ================= */

static void addDoctor(void)
{
    char name[50], spec[50];
    int id = readInt("ID: ", 1, 2000000000);
    readLine("Name: ", name, sizeof name);
    readLine("Specialization: ", spec, sizeof spec);

    sqlite3_stmt *st = prepare("INSERT INTO doctor(id,name,specialization) VALUES(?,?,?);");
    if (!st) return;
    sqlite3_bind_int(st, 1, id);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, spec, -1, SQLITE_TRANSIENT);
    finishWrite(st, "Doctor added.", NULL);
}

static void viewDoctors(void)
{
    printf("\n--- Doctors ---\n");
    printRows(prepare("SELECT id, name, specialization FROM doctor ORDER BY id;"));
}

/* ================= APPOINTMENTS ================= */

static void bookAppointment(void)
{
    char date[20];
    int pid = readInt("Patient ID: ", 1, 2000000000);
    if (!patientExists(pid)) { printf("No patient with ID %d.\n", pid); return; }
    int did = readInt("Doctor ID: ", 1, 2000000000);
    if (!doctorExists(did)) { printf("No doctor with ID %d.\n", did); return; }
    readDate("Date (YYYY-MM-DD): ", date, sizeof date);

    sqlite3_stmt *st = prepare("INSERT INTO appointment(pid,did,date) VALUES(?,?,?);");
    if (!st) return;
    sqlite3_bind_int(st, 1, pid);
    sqlite3_bind_int(st, 2, did);
    sqlite3_bind_text(st, 3, date, -1, SQLITE_TRANSIENT);
    finishWrite(st, "Appointment booked.", NULL);
}

static void viewAppointments(void)
{
    printf("\n--- Appointments ---\n");
    printRows(prepare(
        "SELECT a.id AS appt_id, a.date, p.name AS patient, d.name AS doctor, d.specialization "
        "FROM appointment a JOIN patient p ON p.id=a.pid JOIN doctor d ON d.id=a.did "
        "ORDER BY a.date;"));
}

/* ================= BILLING ================= */

static void addBill(void)
{
    int pid = readInt("Patient ID: ", 1, 2000000000);
    if (!patientExists(pid)) { printf("No patient with ID %d.\n", pid); return; }
    double amt = readMoney("Amount: ");

    sqlite3_stmt *st = prepare("INSERT INTO bill(pid,amount) VALUES(?,?);");
    if (!st) return;
    sqlite3_bind_int(st, 1, pid);
    sqlite3_bind_double(st, 2, amt);
    finishWrite(st, "Bill added.", NULL);
}

static void viewBills(void)
{
    printf("\n--- Bills ---\n");
    printRows(prepare(
        "SELECT b.id AS bill_id, p.name AS patient, printf('%.2f', b.amount) AS amount "
        "FROM bill b JOIN patient p ON p.id=b.pid ORDER BY b.id;"));
}

static void patientTotal(void)
{
    int pid = readInt("Patient ID: ", 1, 2000000000);
    sqlite3_stmt *st = prepare(
        "SELECT p.name, COUNT(b.id) AS bills, printf('%.2f', IFNULL(SUM(b.amount),0)) AS total "
        "FROM patient p LEFT JOIN bill b ON b.pid=p.id WHERE p.id=? GROUP BY p.id;");
    if (!st) return;
    sqlite3_bind_int(st, 1, pid);
    printRows(st);
}

/* ================= MEDICINE ================= */

static void addMedicine(void)
{
    char name[50];
    int id = readInt("ID: ", 1, 2000000000);
    readLine("Name: ", name, sizeof name);
    int qty = readInt("Quantity: ", 0, 1000000);
    double price = readMoney("Price: ");

    sqlite3_stmt *st = prepare("INSERT INTO medicine(id,name,qty,price) VALUES(?,?,?,?);");
    if (!st) return;
    sqlite3_bind_int(st, 1, id);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 3, qty);
    sqlite3_bind_double(st, 4, price);
    finishWrite(st, "Medicine added.", NULL);
}

static void viewMedicines(void)
{
    printf("\n--- Medicines ---\n");
    printRows(prepare("SELECT id, name, qty, printf('%.2f', price) AS price FROM medicine ORDER BY id;"));
}

static void updateStock(void)
{
    int id = readInt("Medicine ID: ", 1, 2000000000);
    int qty = readInt("New quantity: ", 0, 1000000);
    sqlite3_stmt *st = prepare("UPDATE medicine SET qty=? WHERE id=?;");
    if (!st) return;
    sqlite3_bind_int(st, 1, qty);
    sqlite3_bind_int(st, 2, id);
    finishWrite(st, "Stock updated.", "No medicine with that ID.");
}

/* ================= ROOMS ================= */

static void assignRoom(void)
{
    char type[30];
    int roomNo = readInt("Room No: ", 1, 100000);
    int pid = readInt("Patient ID: ", 1, 2000000000);
    if (!patientExists(pid)) { printf("No patient with ID %d.\n", pid); return; }
    readLine("Room type (General/ICU/Private): ", type, sizeof type);

    sqlite3_stmt *st = prepare("INSERT INTO room(roomNo,pid,type) VALUES(?,?,?);");
    if (!st) return;
    sqlite3_bind_int(st, 1, roomNo);
    sqlite3_bind_int(st, 2, pid);
    sqlite3_bind_text(st, 3, type, -1, SQLITE_TRANSIENT);
    finishWrite(st, "Room assigned.", NULL);
}

static void viewRooms(void)
{
    printf("\n--- Rooms ---\n");
    printRows(prepare(
        "SELECT r.roomNo, r.type, IFNULL(p.name,'(vacant)') AS patient "
        "FROM room r LEFT JOIN patient p ON p.id=r.pid ORDER BY r.roomNo;"));
}

static void dischargeRoom(void)
{
    int roomNo = readInt("Room No to free: ", 1, 100000);
    sqlite3_stmt *st = prepare("DELETE FROM room WHERE roomNo=?;");
    if (!st) return;
    sqlite3_bind_int(st, 1, roomNo);
    finishWrite(st, "Room freed.", "No such room.");
}

/* ================= SAMPLE DATA ================= */

static void loadSampleData(void)
{
    const char *sql =
        "INSERT OR IGNORE INTO patient VALUES(1,'Asha Rao',34,'Fever');"
        "INSERT OR IGNORE INTO patient VALUES(2,'Rohit Sharma',52,'Diabetes');"
        "INSERT OR IGNORE INTO patient VALUES(3,'Meena Iyer',27,'Fracture');"
        "INSERT OR IGNORE INTO doctor VALUES(1,'Dr. Mehta','Cardiology');"
        "INSERT OR IGNORE INTO doctor VALUES(2,'Dr. Khan','Orthopedics');"
        "INSERT OR IGNORE INTO appointment(id,pid,did,date) VALUES(1,1,1,'2026-12-28');"
        "INSERT OR IGNORE INTO appointment(id,pid,did,date) VALUES(2,3,2,'2026-12-29');"
        "INSERT OR IGNORE INTO bill(id,pid,amount) VALUES(1,1,500.50);"
        "INSERT OR IGNORE INTO bill(id,pid,amount) VALUES(2,2,1250.00);"
        "INSERT OR IGNORE INTO medicine VALUES(1,'Paracetamol',200,2.50);"
        "INSERT OR IGNORE INTO medicine VALUES(2,'Metformin',120,4.75);"
        "INSERT OR IGNORE INTO room VALUES(101,3,'General');"
        "INSERT OR IGNORE INTO room VALUES(201,NULL,'ICU');";
    if (runSQL(sql)) printf("Sample data loaded (existing records were kept).\n");
}

/* ================= MAIN ================= */

static void printMenu(void)
{
    printf("\n===== HOSPITAL MANAGEMENT SYSTEM =====\n"
           " 1 Add Patient        2 View Patients      3 Search Patient\n"
           " 4 Update Patient     5 Delete Patient\n"
           " 6 Add Doctor         7 View Doctors\n"
           " 8 Book Appointment   9 View Appointments\n"
           "10 Add Bill          11 View Bills        12 Patient Bill Total\n"
           "13 Add Medicine      14 View Medicines    15 Update Stock\n"
           "16 Assign Room       17 View Rooms        18 Free Room\n"
           "19 Load Sample Data\n"
           " 0 Exit\n");
}

int main(void)
{
    if (sqlite3_open(DB_FILE, &db) != SQLITE_OK) {
        fprintf(stderr, "Database opening failed: %s\n", sqlite3_errmsg(db));
        return 1;
    }
    createTables();
    login();

    for (;;) {
        printMenu();
        switch (readInt("Enter choice: ", 0, 19)) {
            case 1:  addPatient();       break;
            case 2:  viewPatients();     break;
            case 3:  searchPatient();    break;
            case 4:  updatePatient();    break;
            case 5:  deletePatient();    break;
            case 6:  addDoctor();        break;
            case 7:  viewDoctors();      break;
            case 8:  bookAppointment();  break;
            case 9:  viewAppointments(); break;
            case 10: addBill();          break;
            case 11: viewBills();        break;
            case 12: patientTotal();     break;
            case 13: addMedicine();      break;
            case 14: viewMedicines();    break;
            case 15: updateStock();      break;
            case 16: assignRoom();       break;
            case 17: viewRooms();        break;
            case 18: dischargeRoom();    break;
            case 19: loadSampleData();   break;
            case 0:
                printf("Goodbye.\n");
                shutdownAndExit(0);
        }
    }
}
