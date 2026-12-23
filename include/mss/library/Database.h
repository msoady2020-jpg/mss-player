#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

namespace mss::library {

// Thin RAII wrapper over SQLite. No ORM, no exceptions: every call reports
// success through its return value and a human-readable error.
class Database {
public:
    Database() = default;
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool open(const std::string& path, std::string& error);
    void close();
    [[nodiscard]] bool isOpen() const { return db_ != nullptr; }
    [[nodiscard]] const std::string& path() const { return path_; }

    bool exec(const std::string& sql, std::string& error);
    [[nodiscard]] int64_t lastInsertRowId() const;
    [[nodiscard]] int userVersion() const;
    bool setUserVersion(int version);
    [[nodiscard]] std::string lastError() const;

    class Statement {
    public:
        Statement() = default;
        Statement(sqlite3* db, sqlite3_stmt* stmt) : db_(db), stmt_(stmt) {}
        ~Statement();
        Statement(Statement&& other) noexcept;
        Statement& operator=(Statement&& other) noexcept;
        Statement(const Statement&) = delete;
        Statement& operator=(const Statement&) = delete;

        [[nodiscard]] bool valid() const { return stmt_ != nullptr; }
        void bindNull(int index);
        void bind(int index, int value);
        void bind(int index, int64_t value);
        void bind(int index, double value);
        void bind(int index, const std::string& value);
        void bind(int index, bool value);
        // Returns true when a row is available.
        bool step();
        void reset();

        [[nodiscard]] int columnInt(int index) const;
        [[nodiscard]] int64_t columnInt64(int index) const;
        [[nodiscard]] double columnDouble(int index) const;
        [[nodiscard]] std::string columnText(int index) const;
        [[nodiscard]] bool columnBool(int index) const;
        [[nodiscard]] bool isNull(int index) const;
        [[nodiscard]] int columnCount() const;

    private:
        sqlite3* db_ = nullptr;
        sqlite3_stmt* stmt_ = nullptr;
    };

    // Prepares a statement. `error` receives the SQLite message on failure.
    Statement prepare(const std::string& sql, std::string* error = nullptr);

    bool begin();
    bool commit();
    bool rollback();

private:
    sqlite3* db_ = nullptr;
    std::string path_;
};

}  // namespace mss::library
