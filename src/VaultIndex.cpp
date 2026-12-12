#include "VaultIndex.h"

#include "PageMetadata.h"
#include "SheetIO.h"

#include <sqlite3.h>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QMetaObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

namespace {

constexpr int kWatcherDebounceMs = 250;
constexpr qsizetype kMaxWatchedFiles = 2048;

struct SqliteStmt {
    sqlite3_stmt* handle{nullptr};

    SqliteStmt() = default;
    ~SqliteStmt()
    {
        if (handle) {
            sqlite3_finalize(handle);
        }
    }

    SqliteStmt(const SqliteStmt&) = delete;
    SqliteStmt& operator=(const SqliteStmt&) = delete;

    bool prepare(sqlite3* db, const char* sql)
    {
        if (handle) {
            sqlite3_finalize(handle);
            handle = nullptr;
        }
        return sqlite3_prepare_v2(db, sql, -1, &handle, nullptr) == SQLITE_OK;
    }

    void bindText(int index, const QString& value) const
    {
        const QByteArray utf8 = value.toUtf8();
        sqlite3_bind_text(handle, index, utf8.constData(), static_cast<int>(utf8.size()), SQLITE_TRANSIENT);
    }

    void bindInt64(int index, qint64 value) const
    {
        sqlite3_bind_int64(handle, index, static_cast<sqlite3_int64>(value));
    }

    void bindInt(int index, int value) const
    {
        sqlite3_bind_int(handle, index, value);
    }

    [[nodiscard]] QString columnText(int col) const
    {
        const unsigned char* raw = sqlite3_column_text(handle, col);
        const int bytes = sqlite3_column_bytes(handle, col);
        if (!raw || bytes <= 0) {
            return {};
        }
        return QString::fromUtf8(reinterpret_cast<const char*>(raw), bytes);
    }

    [[nodiscard]] qint64 columnInt64(int col) const
    {
        return static_cast<qint64>(sqlite3_column_int64(handle, col));
    }
};

bool execSql(sqlite3* db, const char* sql)
{
    char* errMsg = nullptr;
    const int rc = sqlite3_exec(db, sql, nullptr, nullptr, &errMsg);
    if (errMsg) {
        sqlite3_free(errMsg);
    }
    return rc == SQLITE_OK;
}

bool isPathInHiddenDirectory(const QString& relPath)
{
    const QStringList parts = relPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
        if (parts.at(i).startsWith(QLatin1Char('.'))
            || parts.at(i) == QStringLiteral("_trash")) {
            return true;
        }
    }
    return false;
}

QString indexedTitleForFile(const QFileInfo& info)
{
    if (SheetIO::isSheetFile(info.fileName())) {
        return info.fileName();
    }
    return info.completeBaseName();
}

bool readIndexableContent(const QFileInfo& info, const QString& filePath, QString& outContent)
{
    const QString fileName = info.fileName();
    if (fileName.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return false;
        }
        outContent = QString::fromUtf8(file.readAll());
        file.close();
        return true;
    }

    if (SheetIO::isCsvFile(fileName)) {
        outContent = SheetIO::extractCsvTextForIndex(filePath);
        return true;
    }

    if (SheetIO::isXlsxFile(fileName)) {
        outContent = SheetIO::extractXlsxTextForIndex(filePath);
        return true;
    }

    return false;
}

QString stripKnownExtension(QString path)
{
    if (path.endsWith(QStringLiteral(".xlsx"), Qt::CaseInsensitive)) {
        path.chop(5);
    } else if (path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive)) {
        path.chop(4);
    } else if (path.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        path.chop(3);
    }
    return path;
}

struct DiskNoteRecord {
    QString relPath;
    QString title;
    QString displayTitle;
    QString icon;
    bool favorite{false};
    qint64 mtimeMs{0};
    QString content;
};

void extractNoteMetadataFields(const QFileInfo& info,
                               const QString& title,
                               const QString& content,
                               QString& outDisplayTitle,
                               QString& outIcon,
                               bool& outFavorite)
{
    outDisplayTitle = title;
    outIcon.clear();
    outFavorite = false;

    if (!info.fileName().endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        return;
    }

    PageMetadata meta;
    QString ignoredBody;
    PageMetadataIO::parseDocument(content, meta, ignoredBody);
    if (!meta.title.trimmed().isEmpty()) {
        outDisplayTitle = meta.title.trimmed();
    }
    outIcon = meta.icon.trimmed();
    outFavorite = meta.favorite;
}

} // namespace

VaultIndex::VaultIndex(QObject* parent)
    : QObject(parent)
    , m_watcher(new QFileSystemWatcher(this))
    , m_rescanDebounceTimer(new QTimer(this))
{
    m_rescanDebounceTimer->setSingleShot(true);
    m_rescanDebounceTimer->setInterval(kWatcherDebounceMs);

    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &VaultIndex::onWatchedDirectoryChanged);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &VaultIndex::onWatchedFileChanged);
    connect(m_rescanDebounceTimer, &QTimer::timeout, this, &VaultIndex::runIncrementalScanAsync);
}

VaultIndex::~VaultIndex()
{
    m_abortRequested.store(true);
    m_generation.fetch_add(1);
    for (QFuture<void>& future : m_activeScans) {
        if (future.isValid()) {
            future.waitForFinished();
        }
    }
    m_activeScans.clear();

    std::lock_guard<std::mutex> lock(m_mutex);
    closeDatabaseLocked();
}

void VaultIndex::setVaultPath(const QString& vaultPath)
{
    m_rescanDebounceTimer->stop();
    m_generation.fetch_add(1);
    for (QFuture<void>& future : m_activeScans) {
        if (future.isValid()) {
            future.waitForFinished();
        }
    }
    m_activeScans.clear();

    const QFileInfo dirInfo(vaultPath);
    const QString canonical = (dirInfo.exists() && dirInfo.isDir())
        ? dirInfo.canonicalFilePath()
        : QString{};

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        closeDatabaseLocked();
        m_vaultPath = canonical;
        if (!m_vaultPath.isEmpty()) {
            openDatabaseForVaultLocked(m_vaultPath);
        }
    }

    if (!m_watcher->directories().isEmpty()) {
        m_watcher->removePaths(m_watcher->directories());
    }
    if (!m_watcher->files().isEmpty()) {
        m_watcher->removePaths(m_watcher->files());
    }

    if (!canonical.isEmpty()) {
        m_watcher->addPath(canonical);
        runIncrementalScanAsync();
    } else {
        emit scanStatusChanged(false);
        emit indexUpdated();
    }
}

QString VaultIndex::vaultPath() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_vaultPath;
}

bool VaultIndex::isReady() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_db != nullptr && !m_vaultPath.isEmpty();
}

bool VaultIndex::openDatabaseForVaultLocked(const QString& canonicalVaultPath)
{
    QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (cacheDir.isEmpty()) {
        cacheDir = QDir::tempPath() + QStringLiteral("/folio-cache");
    }

    QDir().mkpath(cacheDir);

    const QByteArray hashHex = QCryptographicHash::hash(
                                   canonicalVaultPath.toUtf8(),
                                   QCryptographicHash::Sha256)
                                   .toHex()
                                   .left(16);

    const QString dbPath = QDir(cacheDir).filePath(
        QStringLiteral("vault_%1.sqlite3").arg(QString::fromLatin1(hashHex)));

    const QByteArray dbPathUtf8 = dbPath.toUtf8();
    const int rc = sqlite3_open_v2(
        dbPathUtf8.constData(),
        &m_db,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
        nullptr);

    if (rc != SQLITE_OK) {
        closeDatabaseLocked();
        return false;
    }

    sqlite3_busy_timeout(m_db, 3000);
    execSql(m_db, "PRAGMA journal_mode=WAL;");
    execSql(m_db, "PRAGMA synchronous=NORMAL;");
    execSql(m_db, "PRAGMA temp_store=MEMORY;");

    if (!initializeSchemaLocked()) {
        closeDatabaseLocked();
        return false;
    }

    return true;
}

void VaultIndex::closeDatabaseLocked()
{
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

bool VaultIndex::initializeSchemaLocked()
{
    constexpr auto kSchemaSql = R"sql(
        CREATE TABLE IF NOT EXISTS notes (
            id INTEGER PRIMARY KEY,
            rel_path TEXT UNIQUE NOT NULL,
            title TEXT NOT NULL,
            display_title TEXT NOT NULL DEFAULT '',
            icon TEXT NOT NULL DEFAULT '',
            favorite INTEGER NOT NULL DEFAULT 0,
            mtime INTEGER NOT NULL
        );

        CREATE VIRTUAL TABLE IF NOT EXISTS notes_fts USING fts5(
            rel_path UNINDEXED,
            title,
            content,
            tokenize='unicode61'
        );

        CREATE TABLE IF NOT EXISTS links (
            source_path TEXT NOT NULL,
            target_title TEXT NOT NULL,
            context_snippet TEXT NOT NULL
        );

        CREATE INDEX IF NOT EXISTS idx_notes_title_nocase
            ON notes(title COLLATE NOCASE);

        CREATE INDEX IF NOT EXISTS idx_notes_display_title_nocase
            ON notes(display_title COLLATE NOCASE);

        CREATE INDEX IF NOT EXISTS idx_links_target_nocase
            ON links(target_title COLLATE NOCASE);

        CREATE INDEX IF NOT EXISTS idx_links_source
            ON links(source_path);
    )sql";

    if (!execSql(m_db, kSchemaSql)) {
        return false;
    }

    // Safe idempotent migration for caches created by v0.2–v0.6.
    const bool addedDisplay = execSql(m_db, "ALTER TABLE notes ADD COLUMN display_title TEXT NOT NULL DEFAULT '';");
    const bool addedIcon = execSql(m_db, "ALTER TABLE notes ADD COLUMN icon TEXT NOT NULL DEFAULT '';");
    const bool addedFav = execSql(m_db, "ALTER TABLE notes ADD COLUMN favorite INTEGER NOT NULL DEFAULT 0;");
    if (addedDisplay || addedIcon || addedFav) {
        execSql(m_db, "UPDATE notes SET mtime = 0;");
    }
    execSql(m_db, "CREATE INDEX IF NOT EXISTS idx_notes_display_title_nocase ON notes(display_title COLLATE NOCASE);");
    execSql(m_db, "CREATE INDEX IF NOT EXISTS idx_notes_favorite ON notes(favorite) WHERE favorite = 1;");
    return true;
}

bool VaultIndex::upsertFileLocked(const QString& relPath,
                                  const QString& title,
                                  const QString& displayTitle,
                                  const QString& icon,
                                  bool favorite,
                                  qint64 mtimeMs,
                                  const QString& content)
{
    if (!m_db) {
        return false;
    }

    {
        SqliteStmt stmt;
        if (!stmt.prepare(
                m_db,
                "INSERT INTO notes(rel_path, title, display_title, icon, favorite, mtime) "
                "VALUES(?1, ?2, ?3, ?4, ?5, ?6) "
                "ON CONFLICT(rel_path) DO UPDATE SET "
                "title=excluded.title, display_title=excluded.display_title, "
                "icon=excluded.icon, favorite=excluded.favorite, mtime=excluded.mtime;")) {
            return false;
        }
        stmt.bindText(1, relPath);
        stmt.bindText(2, title);
        stmt.bindText(3, displayTitle);
        stmt.bindText(4, icon);
        stmt.bindInt(5, favorite ? 1 : 0);
        stmt.bindInt64(6, mtimeMs);
        if (sqlite3_step(stmt.handle) != SQLITE_DONE) {
            return false;
        }
    }

    {
        SqliteStmt delFts;
        if (!delFts.prepare(m_db, "DELETE FROM notes_fts WHERE rel_path = ?1;")) {
            return false;
        }
        delFts.bindText(1, relPath);
        if (sqlite3_step(delFts.handle) != SQLITE_DONE) {
            return false;
        }

        const QString ftsTitle = (displayTitle.isEmpty() || displayTitle.compare(title, Qt::CaseInsensitive) == 0)
            ? title
            : (displayTitle + QLatin1Char(' ') + title);

        SqliteStmt insFts;
        if (!insFts.prepare(m_db, "INSERT INTO notes_fts(rel_path, title, content) VALUES(?1, ?2, ?3);")) {
            return false;
        }
        insFts.bindText(1, relPath);
        insFts.bindText(2, ftsTitle);
        insFts.bindText(3, content);
        if (sqlite3_step(insFts.handle) != SQLITE_DONE) {
            return false;
        }
    }

    {
        SqliteStmt delLinks;
        if (!delLinks.prepare(m_db, "DELETE FROM links WHERE source_path = ?1;")) {
            return false;
        }
        delLinks.bindText(1, relPath);
        if (sqlite3_step(delLinks.handle) != SQLITE_DONE) {
            return false;
        }

        const QVector<ExtractedLink> extracted = extractWikilinks(content);
        if (!extracted.isEmpty()) {
            SqliteStmt insLink;
            if (!insLink.prepare(
                    m_db,
                    "INSERT INTO links(source_path, target_title, context_snippet) VALUES(?1, ?2, ?3);")) {
                return false;
            }

            for (const ExtractedLink& link : extracted) {
                sqlite3_reset(insLink.handle);
                sqlite3_clear_bindings(insLink.handle);
                insLink.bindText(1, relPath);
                insLink.bindText(2, link.targetTitle);
                insLink.bindText(3, link.contextSnippet);
                if (sqlite3_step(insLink.handle) != SQLITE_DONE) {
                    return false;
                }
            }
        }
    }

    return true;
}

bool VaultIndex::deleteRelPathLocked(const QString& relPath)
{
    if (!m_db) {
        return false;
    }

    auto runDelete = [this, &relPath](const char* sql) {
        SqliteStmt stmt;
        if (!stmt.prepare(m_db, sql)) {
            return false;
        }
        stmt.bindText(1, relPath);
        return sqlite3_step(stmt.handle) == SQLITE_DONE;
    };

    return runDelete("DELETE FROM notes WHERE rel_path = ?1;")
        && runDelete("DELETE FROM notes_fts WHERE rel_path = ?1;")
        && runDelete("DELETE FROM links WHERE source_path = ?1;");
}

QString VaultIndex::relativePathForInputLocked(const QString& absPath) const
{
    if (absPath.isEmpty() || m_vaultPath.isEmpty()) {
        return {};
    }

    const QFileInfo info(absPath);
    QString normalized = info.exists() ? info.canonicalFilePath() : QString{};
    if (normalized.isEmpty()) {
        const QString parentCanon = info.dir().exists() ? info.dir().canonicalPath() : info.absolutePath();
        normalized = QDir::cleanPath(QDir(parentCanon).filePath(info.fileName()));
    }

    const QString relPath = QDir(m_vaultPath).relativeFilePath(normalized);
    if (relPath.isEmpty() || relPath == QStringLiteral(".") || relPath.startsWith(QStringLiteral(".."))) {
        return {};
    }
    return relPath;
}

void VaultIndex::indexSingleFile(const QString& absFilePath)
{
    if (absFilePath.isEmpty()) {
        return;
    }

    QString currentVault;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_db || m_vaultPath.isEmpty()) {
            return;
        }
        currentVault = m_vaultPath;
    }

    const QFileInfo info(absFilePath);
    if (!info.exists() || !info.isFile()) {
        removeSingleFile(absFilePath);
        return;
    }

    if (!isSupportedVaultFile(info.fileName())) {
        return;
    }

    const QString canonicalFile = info.canonicalFilePath();
    const QString relPath = QDir(currentVault).relativeFilePath(canonicalFile);
    if (relPath.isEmpty() || relPath.startsWith(QStringLiteral("..")) || isPathInHiddenDirectory(relPath)) {
        return;
    }

    QString content;
    if (!readIndexableContent(info, canonicalFile, content)) {
        return;
    }

    const QString title = indexedTitleForFile(info);
    QString displayTitle;
    QString icon;
    bool favorite = false;
    extractNoteMetadataFields(info, title, content, displayTitle, icon, favorite);
    const qint64 mtimeMs = info.lastModified().toMSecsSinceEpoch();

    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_db && m_vaultPath == currentVault) {
            if (execSql(m_db, "BEGIN IMMEDIATE;")) {
                if (upsertFileLocked(relPath, title, displayTitle, icon, favorite, mtimeMs, content)) {
                    changed = execSql(m_db, "COMMIT;");
                } else {
                    execSql(m_db, "ROLLBACK;");
                }
            }
        }
    }

    if (changed) {
        emit indexUpdated();
    }
}

void VaultIndex::removeSingleFile(const QString& absFilePath)
{
    if (absFilePath.isEmpty()) {
        return;
    }

    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_db || m_vaultPath.isEmpty()) {
            return;
        }

        const QString relPath = relativePathForInputLocked(absFilePath);
        if (relPath.isEmpty()) {
            return;
        }

        if (execSql(m_db, "BEGIN IMMEDIATE;")) {
            if (deleteRelPathLocked(relPath)) {
                changed = execSql(m_db, "COMMIT;");
            } else {
                execSql(m_db, "ROLLBACK;");
            }
        }
    }

    if (changed) {
        emit indexUpdated();
    }
}

void VaultIndex::removeDirectoryPrefix(const QString& absDirPath)
{
    if (absDirPath.isEmpty()) {
        return;
    }

    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_db || m_vaultPath.isEmpty()) {
            return;
        }

        const QString relDir = relativePathForInputLocked(absDirPath);
        if (relDir.isEmpty()) {
            return;
        }

        const QString likePrefix = escapeLikePattern(relDir) + QStringLiteral("/%");
        auto runPrefixDelete = [this, &likePrefix](const char* sql) {
            SqliteStmt stmt;
            if (!stmt.prepare(m_db, sql)) {
                return false;
            }
            stmt.bindText(1, likePrefix);
            return sqlite3_step(stmt.handle) == SQLITE_DONE;
        };

        if (execSql(m_db, "BEGIN IMMEDIATE;")) {
            const bool ok = runPrefixDelete("DELETE FROM notes WHERE rel_path LIKE ?1 ESCAPE '\\';")
                && runPrefixDelete("DELETE FROM notes_fts WHERE rel_path LIKE ?1 ESCAPE '\\';")
                && runPrefixDelete("DELETE FROM links WHERE source_path LIKE ?1 ESCAPE '\\';");
            if (ok) {
                changed = execSql(m_db, "COMMIT;");
            } else {
                execSql(m_db, "ROLLBACK;");
            }
        }
    }

    if (changed) {
        emit indexUpdated();
    }
}

void VaultIndex::scheduleIncrementalRescan()
{
    if (isReady()) {
        m_rescanDebounceTimer->start();
    }
}

void VaultIndex::onWatchedDirectoryChanged(const QString& dirPath)
{
    Q_UNUSED(dirPath);
    scheduleIncrementalRescan();
}

void VaultIndex::onWatchedFileChanged(const QString& filePath)
{
    indexSingleFile(filePath);
    if (QFileInfo::exists(filePath) && !m_watcher->files().contains(filePath)) {
        m_watcher->addPath(filePath);
    }
}

void VaultIndex::updateWatchedPaths(const QStringList& directories, const QStringList& files)
{
    auto syncWatchList = [](const QStringList& currentList, const QStringList& desiredList,
                            auto removeFn, auto addFn) {
        const QSet<QString> desiredSet(desiredList.cbegin(), desiredList.cend());
        const QSet<QString> existingSet(currentList.cbegin(), currentList.cend());

        QStringList toRemove;
        for (const QString& path : existingSet) {
            if (!desiredSet.contains(path)) {
                toRemove.append(path);
            }
        }
        if (!toRemove.isEmpty()) {
            removeFn(toRemove);
        }

        QStringList toAdd;
        for (const QString& path : desiredSet) {
            if (!existingSet.contains(path)) {
                toAdd.append(path);
            }
        }
        if (!toAdd.isEmpty()) {
            addFn(toAdd);
        }
    };

    syncWatchList(
        m_watcher->directories(),
        directories,
        [this](const QStringList& p) { m_watcher->removePaths(p); },
        [this](const QStringList& p) { m_watcher->addPaths(p); });

    syncWatchList(
        m_watcher->files(),
        files,
        [this](const QStringList& p) { m_watcher->removePaths(p); },
        [this](const QStringList& p) { m_watcher->addPaths(p); });
}

void VaultIndex::runIncrementalScanAsync()
{
    m_activeScans.erase(
        std::remove_if(m_activeScans.begin(), m_activeScans.end(), [](const QFuture<void>& f) {
            return !f.isValid() || f.isFinished();
        }),
        m_activeScans.end());

    QString vaultToScan;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_db || m_vaultPath.isEmpty()) {
            emit scanStatusChanged(false);
            return;
        }
        vaultToScan = m_vaultPath;
    }

    const std::uint64_t expectedGen = m_generation.fetch_add(1) + 1;
    emit scanStatusChanged(true);

    QFuture<void> future = QtConcurrent::run([this, vaultToScan, expectedGen]() {
        auto isCancelled = [this, expectedGen]() {
            return m_abortRequested.load() || m_generation.load() != expectedGen;
        };

        auto finishStatusIfCurrent = [this, expectedGen]() {
            if (!m_abortRequested.load() && m_generation.load() == expectedGen) {
                QMetaObject::invokeMethod(
                    this,
                    [this, expectedGen]() {
                        if (!m_abortRequested.load() && m_generation.load() == expectedGen) {
                            emit scanStatusChanged(false);
                        }
                    },
                    Qt::QueuedConnection);
            }
        };

        // Step 1: Load existing (rel_path -> mtime) map from SQLite.
        QHash<QString, qint64> indexedMtimes;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (!m_db || m_vaultPath != vaultToScan || isCancelled()) {
                finishStatusIfCurrent();
                return;
            }
            SqliteStmt stmt;
            if (stmt.prepare(m_db, "SELECT rel_path, mtime FROM notes;")) {
                while (sqlite3_step(stmt.handle) == SQLITE_ROW) {
                    indexedMtimes.insert(stmt.columnText(0), stmt.columnInt64(1));
                }
            }
        }

        // Step 2: Walk disk off the GUI thread to detect new, modified, or deleted files.
        QStringList discoveredDirs;
        discoveredDirs.append(vaultToScan);
        QStringList discoveredFiles;

        QSet<QString> seenRelPaths;
        QVector<DiskNoteRecord> toUpsert;

        const QDir vaultDir(vaultToScan);
        QDirIterator it(
            vaultToScan,
            QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
            QDirIterator::Subdirectories);

        while (it.hasNext()) {
            if (isCancelled()) {
                finishStatusIfCurrent();
                return;
            }

            const QString entryPath = it.next();
            const QFileInfo info = it.fileInfo();
            const QString relPath = vaultDir.relativeFilePath(entryPath);

            if (info.isDir()) {
                const QString dirName = info.fileName();
                if (!dirName.startsWith(QLatin1Char('.')) && !isPathInHiddenDirectory(relPath + QStringLiteral("/x"))) {
                    discoveredDirs.append(entryPath);
                }
                continue;
            }

            if (!isSupportedVaultFile(info.fileName())) {
                continue;
            }
            if (isPathInHiddenDirectory(relPath)) {
                continue;
            }

            seenRelPaths.insert(relPath);
            if (discoveredFiles.size() < kMaxWatchedFiles) {
                discoveredFiles.append(entryPath);
            }
            const qint64 mtimeMs = info.lastModified().toMSecsSinceEpoch();

            const auto found = indexedMtimes.constFind(relPath);
            if (found != indexedMtimes.constEnd() && found.value() == mtimeMs) {
                continue;
            }

            QString content;
            if (!readIndexableContent(info, entryPath, content)) {
                continue;
            }

            DiskNoteRecord rec;
            rec.relPath = relPath;
            rec.title = indexedTitleForFile(info);
            extractNoteMetadataFields(info, rec.title, content, rec.displayTitle, rec.icon, rec.favorite);
            rec.mtimeMs = mtimeMs;
            rec.content = std::move(content);
            toUpsert.append(std::move(rec));
        }

        QStringList toDelete;
        for (auto mapIt = indexedMtimes.cbegin(); mapIt != indexedMtimes.cend(); ++mapIt) {
            if (!seenRelPaths.contains(mapIt.key())) {
                toDelete.append(mapIt.key());
            }
        }

        if (isCancelled()) {
            finishStatusIfCurrent();
            return;
        }

        // Step 3: Commit all incremental changes inside a single WAL transaction.
        bool dbModified = false;
        if (!toUpsert.isEmpty() || !toDelete.isEmpty()) {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_db && m_vaultPath == vaultToScan && !isCancelled()) {
                if (execSql(m_db, "BEGIN IMMEDIATE;")) {
                    bool ok = true;
                    for (const QString& rel : toDelete) {
                        if (!deleteRelPathLocked(rel)) {
                            ok = false;
                            break;
                        }
                    }
                    if (ok) {
                        for (const DiskNoteRecord& rec : toUpsert) {
                            if (!upsertFileLocked(rec.relPath,
                                                  rec.title,
                                                  rec.displayTitle,
                                                  rec.icon,
                                                  rec.favorite,
                                                  rec.mtimeMs,
                                                  rec.content)) {
                                ok = false;
                                break;
                            }
                        }
                    }
                    if (ok) {
                        dbModified = execSql(m_db, "COMMIT;");
                    } else {
                        execSql(m_db, "ROLLBACK;");
                    }
                }
            }
        }

        if (isCancelled()) {
            finishStatusIfCurrent();
            return;
        }

        QMetaObject::invokeMethod(
            this,
            [this, expectedGen, discoveredDirs, discoveredFiles, dbModified]() {
                if (m_abortRequested.load() || m_generation.load() != expectedGen) {
                    return;
                }
                updateWatchedPaths(discoveredDirs, discoveredFiles);
                emit scanStatusChanged(false);
                if (dbModified) {
                    emit indexUpdated();
                }
            },
            Qt::QueuedConnection);
    });

    m_activeScans.append(std::move(future));
}

QVector<VaultIndex::SearchResult> VaultIndex::search(const QString& query, int limit) const
{
    QVector<SearchResult> results;
    if (limit <= 0) {
        return results;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || m_vaultPath.isEmpty()) {
        return results;
    }

    const QDir vaultDir(m_vaultPath);
    const QString trimmed = query.trimmed();

    // Empty query: show most recently modified notes and spreadsheets.
    if (trimmed.isEmpty()) {
        SqliteStmt stmt;
        if (stmt.prepare(
                m_db,
                "SELECT rel_path, CASE WHEN display_title != '' THEN display_title ELSE title END, icon "
                "FROM notes ORDER BY mtime DESC LIMIT ?1;")) {
            stmt.bindInt(1, limit);
            while (sqlite3_step(stmt.handle) == SQLITE_ROW) {
                SearchResult r;
                r.relPath = stmt.columnText(0);
                r.absPath = vaultDir.filePath(r.relPath);
                r.title = stmt.columnText(1);
                r.icon = stmt.columnText(2);
                r.isTitleMatch = true;
                results.append(std::move(r));
            }
        }
        return results;
    }

    QSet<QString> seenPaths;
    const QString escapedLike = escapeLikePattern(trimmed);

    // Tier 1: Exact and prefix title matches first.
    {
        SqliteStmt stmt;
        if (stmt.prepare(
                m_db,
                "SELECT rel_path, CASE WHEN display_title != '' THEN display_title ELSE title END, icon "
                "FROM notes "
                "WHERE title LIKE ?1 ESCAPE '\\' COLLATE NOCASE "
                "   OR display_title LIKE ?1 ESCAPE '\\' COLLATE NOCASE "
                "ORDER BY (LOWER(title) = LOWER(?2) OR LOWER(display_title) = LOWER(?2)) DESC, "
                "         LENGTH(title) ASC, mtime DESC "
                "LIMIT ?3;")) {
            stmt.bindText(1, escapedLike + QLatin1Char('%'));
            stmt.bindText(2, trimmed);
            stmt.bindInt(3, limit);
            while (sqlite3_step(stmt.handle) == SQLITE_ROW && results.size() < limit) {
                const QString rel = stmt.columnText(0);
                if (seenPaths.contains(rel)) {
                    continue;
                }
                seenPaths.insert(rel);
                SearchResult r;
                r.relPath = rel;
                r.absPath = vaultDir.filePath(rel);
                r.title = stmt.columnText(1);
                r.icon = stmt.columnText(2);
                r.isTitleMatch = true;
                results.append(std::move(r));
            }
        }
    }

    // Tier 2: Substring title matches not already in Tier 1.
    if (results.size() < limit) {
        SqliteStmt stmt;
        if (stmt.prepare(
                m_db,
                "SELECT rel_path, CASE WHEN display_title != '' THEN display_title ELSE title END, icon "
                "FROM notes "
                "WHERE title LIKE ?1 ESCAPE '\\' COLLATE NOCASE "
                "   OR display_title LIKE ?1 ESCAPE '\\' COLLATE NOCASE "
                "ORDER BY LENGTH(title) ASC, mtime DESC "
                "LIMIT ?2;")) {
            stmt.bindText(1, QLatin1Char('%') + escapedLike + QLatin1Char('%'));
            stmt.bindInt(2, limit);
            while (sqlite3_step(stmt.handle) == SQLITE_ROW && results.size() < limit) {
                const QString rel = stmt.columnText(0);
                if (seenPaths.contains(rel)) {
                    continue;
                }
                seenPaths.insert(rel);
                SearchResult r;
                r.relPath = rel;
                r.absPath = vaultDir.filePath(rel);
                r.title = stmt.columnText(1);
                r.icon = stmt.columnText(2);
                r.isTitleMatch = true;
                results.append(std::move(r));
            }
        }
    }

    // Tier 3: SQLite FTS5 content matches (Markdown text, CSV, and XLSX cells) with BM25 ranking.
    if (results.size() < limit) {
        const QString ftsQuery = buildFtsQuery(trimmed);
        if (!ftsQuery.isEmpty()) {
            SqliteStmt stmt;
            if (stmt.prepare(
                    m_db,
                    "SELECT f.rel_path, "
                    "       CASE WHEN n.display_title != '' THEN n.display_title ELSE n.title END, "
                    "       n.icon, "
                    "       snippet(notes_fts, 2, '', '', '…', 14) "
                    "FROM notes_fts f "
                    "JOIN notes n ON n.rel_path = f.rel_path "
                    "WHERE notes_fts MATCH ?1 "
                    "ORDER BY bm25(notes_fts, 0.0, 4.0, 1.0) "
                    "LIMIT ?2;")) {
                stmt.bindText(1, ftsQuery);
                stmt.bindInt(2, limit * 2);
                while (sqlite3_step(stmt.handle) == SQLITE_ROW && results.size() < limit) {
                    const QString rel = stmt.columnText(0);
                    if (seenPaths.contains(rel)) {
                        continue;
                    }
                    seenPaths.insert(rel);

                    QString snippet = stmt.columnText(3).simplified();
                    SearchResult r;
                    r.relPath = rel;
                    r.absPath = vaultDir.filePath(rel);
                    r.title = stmt.columnText(1);
                    r.icon = stmt.columnText(2);
                    r.snippet = snippet;
                    r.isTitleMatch = false;
                    results.append(std::move(r));
                }
            }
        }
    }

    return results;
}

QVector<VaultIndex::PageSummary> VaultIndex::favoriteNotes() const
{
    QVector<PageSummary> items;
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || m_vaultPath.isEmpty()) {
        return items;
    }

    const QDir vaultDir(m_vaultPath);
    SqliteStmt stmt;
    if (stmt.prepare(
            m_db,
            "SELECT rel_path, CASE WHEN display_title != '' THEN display_title ELSE title END, icon "
            "FROM notes "
            "WHERE favorite = 1 "
            "ORDER BY CASE WHEN display_title != '' THEN display_title ELSE title END COLLATE NOCASE ASC;")) {
        while (sqlite3_step(stmt.handle) == SQLITE_ROW) {
            PageSummary s;
            s.relPath = stmt.columnText(0);
            s.absPath = vaultDir.filePath(s.relPath);
            s.displayTitle = stmt.columnText(1);
            s.icon = stmt.columnText(2);
            s.favorite = true;
            items.append(std::move(s));
        }
    }
    return items;
}

QVector<VaultIndex::PageSummary> VaultIndex::allPages() const
{
    QVector<PageSummary> items;
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || m_vaultPath.isEmpty()) {
        return items;
    }

    const QDir vaultDir(m_vaultPath);
    SqliteStmt stmt;
    if (stmt.prepare(
            m_db,
            "SELECT rel_path, CASE WHEN display_title != '' THEN display_title ELSE title END, icon, favorite "
            "FROM notes "
            "ORDER BY CASE WHEN display_title != '' THEN display_title ELSE title END COLLATE NOCASE ASC;")) {
        while (sqlite3_step(stmt.handle) == SQLITE_ROW) {
            PageSummary s;
            s.relPath = stmt.columnText(0);
            s.absPath = vaultDir.filePath(s.relPath);
            s.displayTitle = stmt.columnText(1);
            s.icon = stmt.columnText(2);
            s.favorite = (sqlite3_column_int(stmt.handle, 3) != 0);
            items.append(std::move(s));
        }
    }
    return items;
}

QHash<QString, VaultIndex::PageSummary> VaultIndex::pageSummariesByAbsPath() const
{
    QHash<QString, PageSummary> map;
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || m_vaultPath.isEmpty()) {
        return map;
    }

    const QDir vaultDir(m_vaultPath);
    SqliteStmt stmt;
    if (stmt.prepare(
            m_db,
            "SELECT rel_path, CASE WHEN display_title != '' THEN display_title ELSE title END, icon, favorite "
            "FROM notes;")) {
        while (sqlite3_step(stmt.handle) == SQLITE_ROW) {
            PageSummary s;
            s.relPath = stmt.columnText(0);
            s.absPath = vaultDir.filePath(s.relPath);
            s.displayTitle = stmt.columnText(1);
            s.icon = stmt.columnText(2);
            s.favorite = (sqlite3_column_int(stmt.handle, 3) != 0);
            map.insert(s.absPath, std::move(s));
        }
    }
    return map;
}

bool VaultIndex::hasExactTitleMatch(const QString& title) const
{
    QString normalized = title.trimmed();
    if (normalized.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        normalized.chop(3);
        normalized = normalized.trimmed();
    }
    if (normalized.isEmpty()) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) {
        return false;
    }

    SqliteStmt stmt;
    if (!stmt.prepare(
            m_db,
            "SELECT 1 FROM notes "
            "WHERE title = ?1 COLLATE NOCASE "
            "   OR display_title = ?1 COLLATE NOCASE "
            "   OR rel_path = ?1 COLLATE NOCASE "
            "LIMIT 1;")) {
        return false;
    }
    stmt.bindText(1, normalized);
    return sqlite3_step(stmt.handle) == SQLITE_ROW;
}

QString VaultIndex::resolveWikilinkTarget(const QString& targetTitle) const
{
    const QString cleaned = normalizeTargetTitle(targetTitle);
    if (cleaned.isEmpty()) {
        return {};
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || m_vaultPath.isEmpty()) {
        return {};
    }

    const QDir vaultDir(m_vaultPath);

    // Explicit sheet targets such as [[Budget.xlsx]], [[finance/Budget.xlsx]], or [[Tasks.csv]].
    if (SheetIO::isSheetFile(cleaned)) {
        {
            SqliteStmt stmt;
            if (stmt.prepare(m_db, "SELECT rel_path FROM notes WHERE rel_path = ?1 COLLATE NOCASE LIMIT 1;")) {
                stmt.bindText(1, cleaned);
                if (sqlite3_step(stmt.handle) == SQLITE_ROW) {
                    return vaultDir.filePath(stmt.columnText(0));
                }
            }
        }

        {
            SqliteStmt stmt;
            if (stmt.prepare(
                    m_db,
                    "SELECT rel_path FROM notes "
                    "WHERE title = ?1 COLLATE NOCASE "
                    "ORDER BY LENGTH(rel_path) ASC LIMIT 1;")) {
                stmt.bindText(1, cleaned);
                if (sqlite3_step(stmt.handle) == SQLITE_ROW) {
                    return vaultDir.filePath(stmt.columnText(0));
                }
            }
        }

        {
            SqliteStmt stmt;
            if (stmt.prepare(
                    m_db,
                    "SELECT rel_path FROM notes "
                    "WHERE rel_path LIKE ?1 ESCAPE '\\' COLLATE NOCASE "
                    "ORDER BY LENGTH(rel_path) ASC LIMIT 1;")) {
                stmt.bindText(1, QStringLiteral("%/") + escapeLikePattern(cleaned));
                if (sqlite3_step(stmt.handle) == SQLITE_ROW) {
                    return vaultDir.filePath(stmt.columnText(0));
                }
            }
        }

        return {};
    }

    // 1. Direct relative path match for Markdown notes (e.g., [[folder/Note]] or [[Note.md]]).
    {
        const QString relCandidate = cleaned + QStringLiteral(".md");
        SqliteStmt stmt;
        if (stmt.prepare(m_db, "SELECT rel_path FROM notes WHERE rel_path = ?1 COLLATE NOCASE LIMIT 1;")) {
            stmt.bindText(1, relCandidate);
            if (sqlite3_step(stmt.handle) == SQLITE_ROW) {
                return vaultDir.filePath(stmt.columnText(0));
            }
        }
    }

    // 2. Case-insensitive Markdown filename OR YAML display_title match (preferring shallowest path).
    {
        SqliteStmt stmt;
        if (stmt.prepare(
                m_db,
                "SELECT rel_path FROM notes "
                "WHERE title = ?1 COLLATE NOCASE OR display_title = ?1 COLLATE NOCASE "
                "ORDER BY (LOWER(title) = LOWER(?1)) DESC, LENGTH(rel_path) ASC LIMIT 1;")) {
            stmt.bindText(1, cleaned);
            if (sqlite3_step(stmt.handle) == SQLITE_ROW) {
                return vaultDir.filePath(stmt.columnText(0));
            }
        }
    }

    // 3. Fallback: match a sheet with matching base name (e.g., [[Budget]] -> Budget.xlsx / Budget.csv).
    for (const QString& ext : {QStringLiteral(".xlsx"), QStringLiteral(".csv")}) {
        SqliteStmt stmt;
        if (stmt.prepare(
                m_db,
                "SELECT rel_path FROM notes "
                "WHERE title = ?1 COLLATE NOCASE OR rel_path = ?1 COLLATE NOCASE "
                "ORDER BY LENGTH(rel_path) ASC LIMIT 1;")) {
            stmt.bindText(1, cleaned + ext);
            if (sqlite3_step(stmt.handle) == SQLITE_ROW) {
                return vaultDir.filePath(stmt.columnText(0));
            }
        }
    }

    return {};
}

QVector<VaultIndex::BacklinkItem> VaultIndex::backlinksForNote(const QString& noteAbsPath) const
{
    QVector<BacklinkItem> items;
    if (noteAbsPath.isEmpty()) {
        return items;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || m_vaultPath.isEmpty()) {
        return items;
    }

    const QDir vaultDir(m_vaultPath);
    const QFileInfo info(noteAbsPath);
    const QString relPath = vaultDir.relativeFilePath(info.canonicalFilePath());
    const QString baseTitle = info.completeBaseName();
    const QString fileName = info.fileName();
    const QString relNoExt = stripKnownExtension(relPath);

    QString displayTitle = baseTitle;
    {
        SqliteStmt titleStmt;
        if (titleStmt.prepare(m_db, "SELECT display_title FROM notes WHERE rel_path = ?1 LIMIT 1;")) {
            titleStmt.bindText(1, relPath);
            if (sqlite3_step(titleStmt.handle) == SQLITE_ROW) {
                const QString dt = titleStmt.columnText(0).trimmed();
                if (!dt.isEmpty()) {
                    displayTitle = dt;
                }
            }
        }
    }

    SqliteStmt stmt;
    if (!stmt.prepare(
            m_db,
            "SELECT l.source_path, "
            "       CASE WHEN n.display_title != '' THEN n.display_title ELSE n.title END, "
            "       l.context_snippet "
            "FROM links l "
            "JOIN notes n ON n.rel_path = l.source_path "
            "WHERE (l.target_title = ?1 COLLATE NOCASE "
            "       OR l.target_title = ?2 COLLATE NOCASE "
            "       OR l.target_title = ?3 COLLATE NOCASE "
            "       OR l.target_title = ?4 COLLATE NOCASE "
            "       OR l.target_title = ?5 COLLATE NOCASE) "
            "  AND l.source_path != ?4 "
            "ORDER BY 2 COLLATE NOCASE ASC;")) {
        return items;
    }

    stmt.bindText(1, baseTitle);
    stmt.bindText(2, fileName);
    stmt.bindText(3, relNoExt);
    stmt.bindText(4, relPath);
    stmt.bindText(5, displayTitle);

    while (sqlite3_step(stmt.handle) == SQLITE_ROW) {
        BacklinkItem item;
        item.sourceRelPath = stmt.columnText(0);
        item.sourceAbsPath = vaultDir.filePath(item.sourceRelPath);
        item.sourceTitle = stmt.columnText(1);
        item.contextSnippet = stmt.columnText(2);
        items.append(std::move(item));
    }

    return items;
}

QVector<VaultIndex::ExtractedLink> VaultIndex::extractWikilinks(const QString& content)
{
    QVector<ExtractedLink> links;
    if (content.isEmpty()) {
        return links;
    }

    static const QRegularExpression fenceOpenRegex(QStringLiteral(R"(^\s{0,3}(`{3,}|~{3,}))"));
    static const QRegularExpression fenceCloseBacktickRegex(QStringLiteral(R"(^\s{0,3}`{3,}\s*$)"));
    static const QRegularExpression fenceCloseTildeRegex(QStringLiteral(R"(^\s{0,3}~{3,}\s*$)"));

    enum class FenceState { None, Backtick, Tilde };
    FenceState fenceState = FenceState::None;

    const QStringList lines = content.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines) {
        QString line = rawLine;
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }

        if (fenceState != FenceState::None) {
            const auto& closeRe = (fenceState == FenceState::Backtick)
                ? fenceCloseBacktickRegex
                : fenceCloseTildeRegex;
            if (closeRe.match(line).hasMatch()) {
                fenceState = FenceState::None;
            }
            continue;
        }

        if (const QRegularExpressionMatch openMatch = fenceOpenRegex.match(line); openMatch.hasMatch()) {
            const QString marker = openMatch.captured(1);
            const QString rest = line.mid(openMatch.capturedEnd(1));
            const bool isBacktick = marker.startsWith(QLatin1Char('`'));
            // Only treat as opening a multi-line fence when not immediately closed inline on the same line.
            if (!(isBacktick && rest.contains(marker))) {
                fenceState = isBacktick ? FenceState::Backtick : FenceState::Tilde;
                continue;
            }
        }

        const qsizetype len = line.size();
        qsizetype i = 0;
        while (i < len) {
            if (line.at(i) == QLatin1Char('`')) {
                qsizetype tickCount = 0;
                while (i + tickCount < len && line.at(i + tickCount) == QLatin1Char('`')) {
                    ++tickCount;
                }
                const QString closingTicks(tickCount, QLatin1Char('`'));
                const qsizetype closePos = line.indexOf(closingTicks, i + tickCount);
                if (closePos >= 0) {
                    i = closePos + tickCount;
                    continue;
                }
                i += tickCount;
                continue;
            }

            if (i + 1 < len && line.at(i) == QLatin1Char('[') && line.at(i + 1) == QLatin1Char('[')) {
                const qsizetype closePos = line.indexOf(QStringLiteral("]]"), i + 2);
                if (closePos > i + 2) {
                    const QString inner = line.mid(i + 2, closePos - (i + 2));
                    if (!inner.contains(QLatin1Char('[')) && !inner.contains(QLatin1Char(']'))) {
                        QString rawTarget = inner;
                        QString alias;
                        const qsizetype pipePos = inner.indexOf(QLatin1Char('|'));
                        if (pipePos >= 0) {
                            rawTarget = inner.left(pipePos);
                            alias = inner.mid(pipePos + 1).trimmed();
                        }

                        const QString normalizedTarget = normalizeTargetTitle(rawTarget);
                        if (!normalizedTarget.isEmpty()) {
                            ExtractedLink link;
                            link.targetTitle = normalizedTarget;
                            link.alias = alias;
                            link.contextSnippet = line.trimmed().left(240);
                            links.append(std::move(link));
                        }
                    }
                    i = closePos + 2;
                    continue;
                }
            }

            ++i;
        }
    }

    return links;
}

QString VaultIndex::buildFtsQuery(const QString& rawQuery)
{
    const QStringList rawTokens = rawQuery.split(QRegularExpression(QStringLiteral(R"(\s+)")), Qt::SkipEmptyParts);
    QStringList ftsTerms;
    ftsTerms.reserve(rawTokens.size());

    for (QString token : rawTokens) {
        token.remove(QLatin1Char('"'));
        token = token.trimmed();
        if (token.isEmpty()) {
            continue;
        }
        ftsTerms.append(QStringLiteral("\"%1\"*").arg(token));
    }

    return ftsTerms.join(QLatin1Char(' '));
}

QString VaultIndex::escapeLikePattern(const QString& input)
{
    QString escaped;
    escaped.reserve(input.size() + 4);
    for (const QChar ch : input) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('%') || ch == QLatin1Char('_')) {
            escaped.append(QLatin1Char('\\'));
        }
        escaped.append(ch);
    }
    return escaped;
}

QString VaultIndex::normalizeTargetTitle(const QString& rawTarget)
{
    QString target = rawTarget.trimmed();
    const qsizetype hashIdx = target.indexOf(QLatin1Char('#'));
    if (hashIdx >= 0) {
        target = target.left(hashIdx).trimmed();
    }
    if (target.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        target.chop(3);
        target = target.trimmed();
    }
    return target;
}

bool VaultIndex::isSupportedVaultFile(const QString& fileName)
{
    return fileName.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)
        || SheetIO::isSheetFile(fileName);
}
