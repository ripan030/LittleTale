#include "repository/database.h"

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <system_error>

#include <fcntl.h>
#include <sqlite3.h>
#include <unistd.h>

namespace littletales {

namespace {

constexpr int kBusyTimeoutMs = 5000;  // Another window may be writing

// Creates what is missing, for the owner only. What already exists keeps its
// permissions.
void createPrivately(const std::string& path) {
    namespace fs = std::filesystem;

    fs::path missing;
    for (const auto& part : fs::path(path).parent_path()) {
        missing /= part;
        if (!fs::exists(missing)) {
            fs::create_directory(missing);
            fs::permissions(missing, fs::perms::owner_all);
        }
    }

    const int file = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (file >= 0) {
        ::close(file);
    } else if (errno != EEXIST) {
        throw std::runtime_error(std::string("Cannot create the file: ") + std::strerror(errno));
    }
}

}  // namespace

bool DatabaseError::isConstraint() const {
    return (code_ & 0xff) == SQLITE_CONSTRAINT;
}

void Statement::Finalize::operator()(sqlite3_stmt* statement) const {
    sqlite3_finalize(statement);
}

Statement::Statement(sqlite3* db, const char* sql) : db_(db) {
    sqlite3_stmt* statement = nullptr;
    check(sqlite3_prepare_v2(db, sql, -1, &statement, nullptr));
    statement_.reset(statement);
}

void Statement::check(int code) const {
    if (code != SQLITE_OK) {
        throw DatabaseError(code, sqlite3_errmsg(db_));
    }
}

Statement& Statement::bind(std::int64_t value) {
    check(sqlite3_bind_int64(statement_.get(), next_++, value));
    return *this;
}

Statement& Statement::bind(const std::string& value) {
    check(sqlite3_bind_text(statement_.get(), next_++, value.data(),
                            static_cast<int>(value.size()), SQLITE_TRANSIENT));
    return *this;
}

bool Statement::step() {
    const int code = sqlite3_step(statement_.get());
    if (code == SQLITE_ROW) return true;
    if (code == SQLITE_DONE) return false;
    throw DatabaseError(code, sqlite3_errmsg(db_));
}

void Statement::run() {
    while (step()) {
    }
}

std::int64_t Statement::integer(int column) const {
    return sqlite3_column_int64(statement_.get(), column);
}

std::string Statement::text(int column) const {
    const unsigned char* value = sqlite3_column_text(statement_.get(), column);
    if (!value) {
        return {};
    }
    return std::string(reinterpret_cast<const char*>(value),
                       sqlite3_column_bytes(statement_.get(), column));
}

std::optional<std::string> Statement::optionalText(int column) const {
    if (sqlite3_column_type(statement_.get(), column) == SQLITE_NULL) {
        return std::nullopt;
    }
    return text(column);
}

void Database::Close::operator()(sqlite3* db) const {
    sqlite3_close(db);
}

Database::Database(const std::string& path) {
    if (path != ":memory:") {
        createPrivately(path);
    }

    sqlite3* db = nullptr;
    const int code = sqlite3_open_v2(
        path.c_str(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    db_.reset(db);  // SQLite gives a handle to close even on failure
    if (code != SQLITE_OK) {
        throw DatabaseError(code, db ? sqlite3_errmsg(db) : sqlite3_errstr(code));
    }
    // SQLite silently opens a file it may not write
    if (sqlite3_db_readonly(db, "main") == 1) {
        throw DatabaseError(SQLITE_READONLY, "The file is read-only.");
    }

    sqlite3_busy_timeout(db, kBusyTimeoutMs);
    execute("PRAGMA foreign_keys = ON");  // Off by default, per connection
}

void Database::execute(const char* sql) {
    const int code = sqlite3_exec(db_.get(), sql, nullptr, nullptr, nullptr);
    if (code != SQLITE_OK) {
        throw DatabaseError(code, sqlite3_errmsg(db_.get()));
    }
}

std::int64_t Database::lastInsertId() const {
    return sqlite3_last_insert_rowid(db_.get());
}

int Database::changes() const {
    return sqlite3_changes(db_.get());
}

void Database::useWriteAheadLog() {
    Statement query = prepare("PRAGMA journal_mode = WAL");
    write_ahead_log_ = query.step() && query.text(0) == "wal";
}

void Database::emptyWriteAheadLog() {
    if (!write_ahead_log_) return;
    try {
        execute("PRAGMA wal_checkpoint(TRUNCATE)");
    } catch (const DatabaseError&) {
        // Done later; what was written is safe where it is
    }
}

Transaction::Transaction(Database& db, Kind kind) : db_(db) {
    // Has to be set before the transaction begins. Without the log, not waiting
    // could damage the database.
    if (kind != Kind::Read) {
        db_.execute(kind == Kind::QuickWrite && db_.usesWriteAheadLog()
                        ? "PRAGMA synchronous = NORMAL"
                        : "PRAGMA synchronous = FULL");
    }
    // A writer takes the lock at once, so what it reads cannot change under it
    db_.execute(kind == Kind::Read ? "BEGIN" : "BEGIN IMMEDIATE");
}

Transaction::~Transaction() {
    if (open_) {
        try {
            db_.execute("ROLLBACK");
        } catch (const DatabaseError&) {
            // SQLite has already rolled back after some errors
        }
    }
}

void Transaction::commit() {
    db_.execute("COMMIT");
    open_ = false;
}

}  // namespace littletales
