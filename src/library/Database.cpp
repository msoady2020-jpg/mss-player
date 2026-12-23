#include "mss/library/Database.h"

#include <sqlite3.h>

#include <utility>

#include "mss/core/Log.h"

namespace mss::library {

Database::~Database() { close(); }

bool Database::open(const std::string& path, std::string& error) {
    close();
    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
    const int rc = sqlite3_open_v2(path.c_str(), &db_, flags, nullptr);
    if (rc != SQLITE_OK) {
        error = db_ ? sqlite3_errmsg(db_) : "sqlite: cannot open database";
        if (db_) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        return false;
    }
    path_ = path;
    sqlite3_busy_timeout(db_, 5000);
    exec("PRAGMA journal_mode=WAL;", error);
    exec("PRAGMA synchronous=NORMAL;", error);
    exec("PRAGMA foreign_keys=ON;", error);
    logInfo("db", "opened " + path);
    return true;
}

void Database::close() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
    path_.clear();
}

bool Database::exec(const std::string& sql, std::string& error) {
    if (!db_) {
        error = "database is not open";
        return false;
    }
    char* message = nullptr;
    const int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &message);
    if (rc != SQLITE_OK) {
        error = message ? message : sqlite3_errmsg(db_);
        if (message) sqlite3_free(message);
        return false;
    }
    if (message) sqlite3_free(message);
    return true;
}

int64_t Database::lastInsertRowId() const { return db_ ? sqlite3_last_insert_rowid(db_) : 0; }

int Database::userVersion() const {
    if (!db_) return 0;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, "PRAGMA user_version;", -1, &stmt, nullptr) != SQLITE_OK) return 0;
    int version = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) version = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return version;
}

bool Database::setUserVersion(int version) {
    std::string error;
    return exec("PRAGMA user_version=" + std::to_string(version) + ";", error);
}

std::string Database::lastError() const {
    if (!db_) return "database is not open";
    const int code = sqlite3_errcode(db_);
    if (code == SQLITE_OK || code == SQLITE_ROW || code == SQLITE_DONE) return {};
    return sqlite3_errmsg(db_);
}

Database::Statement Database::prepare(const std::string& sql, std::string* error) {
    sqlite3_stmt* stmt = nullptr;
    if (!db_) {
        if (error) *error = "database is not open";
        return {};
    }
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        if (error) *error = sqlite3_errmsg(db_);
        return {};
    }
    return Statement(db_, stmt);
}

bool Database::begin() {
    std::string error;
    return exec("BEGIN IMMEDIATE;", error);
}

bool Database::commit() {
    std::string error;
    return exec("COMMIT;", error);
}

bool Database::rollback() {
    std::string error;
    return exec("ROLLBACK;", error);
}

Database::Statement::~Statement() {
    if (stmt_) sqlite3_finalize(stmt_);
}

Database::Statement::Statement(Statement&& other) noexcept : db_(other.db_), stmt_(other.stmt_) {
    other.db_ = nullptr;
    other.stmt_ = nullptr;
}

Database::Statement& Database::Statement::operator=(Statement&& other) noexcept {
    if (this != &other) {
        if (stmt_) sqlite3_finalize(stmt_);
        db_ = other.db_;
        stmt_ = other.stmt_;
        other.db_ = nullptr;
        other.stmt_ = nullptr;
    }
    return *this;
}

void Database::Statement::bindNull(int index) { sqlite3_bind_null(stmt_, index); }
void Database::Statement::bind(int index, int value) { sqlite3_bind_int(stmt_, index, value); }
void Database::Statement::bind(int index, int64_t value) { sqlite3_bind_int64(stmt_, index, value); }
void Database::Statement::bind(int index, double value) { sqlite3_bind_double(stmt_, index, value); }
void Database::Statement::bind(int index, bool value) { sqlite3_bind_int(stmt_, index, value ? 1 : 0); }
void Database::Statement::bind(int index, const std::string& value) {
    sqlite3_bind_text(stmt_, index, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
}

bool Database::Statement::step() {
    if (!stmt_) return false;
    const int rc = sqlite3_step(stmt_);
    return rc == SQLITE_ROW;
}

void Database::Statement::reset() {
    if (stmt_) {
        sqlite3_reset(stmt_);
        sqlite3_clear_bindings(stmt_);
    }
}

int Database::Statement::columnInt(int index) const { return stmt_ ? sqlite3_column_int(stmt_, index) : 0; }
int64_t Database::Statement::columnInt64(int index) const { return stmt_ ? sqlite3_column_int64(stmt_, index) : 0; }
double Database::Statement::columnDouble(int index) const { return stmt_ ? sqlite3_column_double(stmt_, index) : 0.0; }

std::string Database::Statement::columnText(int index) const {
    if (!stmt_) return {};
    const unsigned char* text = sqlite3_column_text(stmt_, index);
    if (!text) return {};
    return std::string(reinterpret_cast<const char*>(text));
}

bool Database::Statement::columnBool(int index) const { return columnInt(index) != 0; }
bool Database::Statement::isNull(int index) const { return !stmt_ || sqlite3_column_type(stmt_, index) == SQLITE_NULL; }
int Database::Statement::columnCount() const { return stmt_ ? sqlite3_column_count(stmt_) : 0; }

}  // namespace mss::library
