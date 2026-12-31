#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

// Just enough of SQLite's C API, with automatic cleanup. Errors are thrown.
namespace littletales {

class DatabaseError : public std::runtime_error {
public:
    DatabaseError(int code, const std::string& message)
        : std::runtime_error(message), code_(code) {}
    bool isConstraint() const;

private:
    int code_;
};

class Statement {
public:
    Statement(sqlite3* db, const char* sql);

    // Fills the next "?" of the statement, left to right
    Statement& bind(std::int64_t value);
    Statement& bind(int value) { return bind(static_cast<std::int64_t>(value)); }
    Statement& bind(const std::string& value);

    bool step();  // True while there is a row to read
    void run();   // For statements that return no rows

    // The current row's columns, counted from 0
    std::int64_t integer(int column) const;
    std::string text(int column) const;  // NULL reads as ""
    std::optional<std::string> optionalText(int column) const;

private:
    void check(int code) const;

    struct Finalize {
        void operator()(sqlite3_stmt* statement) const;
    };
    sqlite3* db_;
    std::unique_ptr<sqlite3_stmt, Finalize> statement_;
    int next_ = 1;
};

// One connection. Not safe for use from two threads at once.
class Database {
public:
    // Opens or creates `path`; ":memory:" gives a database that is never saved.
    // A new file is readable by its owner only.
    explicit Database(const std::string& path);

    void execute(const char* sql);  // Any number of statements, no parameters
    Statement prepare(const char* sql) { return Statement(db_.get(), sql); }
    std::int64_t lastInsertId() const;
    int changes() const;  // Rows the last statement wrote

    // Writes go to a file next to the database first ("-wal"), which is quicker.
    // The setting stays in the database. It has no effect on ":memory:", nor on
    // a disk that cannot do it.
    void useWriteAheadLog();
    bool usesWriteAheadLog() const { return write_ahead_log_; }
    // Moves everything from that file into the database and empties it, so that
    // nothing deleted is left in either. If another program is in the way, it is
    // done later, at the latest when the last one closes the database.
    void emptyWriteAheadLog();

private:
    struct Close {
        void operator()(sqlite3* db) const;
    };
    std::unique_ptr<sqlite3, Close> db_;
    bool write_ahead_log_ = false;
};

// Rolls back unless commit() is reached.
class Transaction {
public:
    // QuickWrite does not wait for the disk. The database stays sound, but a
    // power cut can undo the write, so it is only for what is no great loss.
    enum class Kind { Read, Write, QuickWrite };

    Transaction(Database& db, Kind kind);
    ~Transaction();
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    void commit();

private:
    Database& db_;
    bool open_ = true;
};

}  // namespace littletales
