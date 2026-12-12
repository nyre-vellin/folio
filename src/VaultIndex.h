#pragma once

#include <QFuture>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <atomic>
#include <cstdint>
#include <mutex>

struct sqlite3;
class QFileSystemWatcher;
class QTimer;

class VaultIndex final : public QObject
{
    Q_OBJECT

public:
    struct ExtractedLink {
        QString targetTitle;
        QString alias;
        QString contextSnippet;
    };

    struct SearchResult {
        QString relPath;
        QString absPath;
        QString title;
        QString icon;
        QString snippet;
        bool isTitleMatch{false};
    };

    struct PageSummary {
        QString relPath;
        QString absPath;
        QString displayTitle;
        QString icon;
        bool favorite{false};
    };

    struct BacklinkItem {
        QString sourceRelPath;
        QString sourceAbsPath;
        QString sourceTitle;
        QString contextSnippet;
    };

    explicit VaultIndex(QObject* parent = nullptr);
    ~VaultIndex() override;

    VaultIndex(const VaultIndex&) = delete;
    VaultIndex& operator=(const VaultIndex&) = delete;

    void setVaultPath(const QString& vaultPath);
    [[nodiscard]] QString vaultPath() const;
    [[nodiscard]] bool isReady() const;

    void indexSingleFile(const QString& absFilePath);
    void removeSingleFile(const QString& absFilePath);
    void removeDirectoryPrefix(const QString& absDirPath);
    void scheduleIncrementalRescan();

    [[nodiscard]] QVector<SearchResult> search(const QString& query, int limit = 30) const;
    [[nodiscard]] QVector<PageSummary> favoriteNotes() const;
    [[nodiscard]] QVector<PageSummary> allPages() const;
    [[nodiscard]] QHash<QString, PageSummary> pageSummariesByAbsPath() const;
    [[nodiscard]] bool hasExactTitleMatch(const QString& title) const;
    [[nodiscard]] QString resolveWikilinkTarget(const QString& targetTitle) const;
    [[nodiscard]] QVector<BacklinkItem> backlinksForNote(const QString& noteAbsPath) const;

    [[nodiscard]] static QVector<ExtractedLink> extractWikilinks(const QString& content);

signals:
    void indexUpdated();
    void scanStatusChanged(bool scanning);

private slots:
    void onWatchedDirectoryChanged(const QString& dirPath);
    void onWatchedFileChanged(const QString& filePath);
    void runIncrementalScanAsync();

private:
    bool openDatabaseForVaultLocked(const QString& canonicalVaultPath);
    void closeDatabaseLocked();
    bool initializeSchemaLocked();
    bool upsertFileLocked(const QString& relPath,
                          const QString& title,
                          const QString& displayTitle,
                          const QString& icon,
                          bool favorite,
                          qint64 mtimeMs,
                          const QString& content);
    bool deleteRelPathLocked(const QString& relPath);
    void updateWatchedPaths(const QStringList& directories, const QStringList& files);
    [[nodiscard]] QString relativePathForInputLocked(const QString& absPath) const;
    [[nodiscard]] static QString buildFtsQuery(const QString& rawQuery);
    [[nodiscard]] static QString escapeLikePattern(const QString& input);
    [[nodiscard]] static QString normalizeTargetTitle(const QString& rawTarget);
    [[nodiscard]] static bool isSupportedVaultFile(const QString& fileName);

    mutable std::mutex m_mutex;
    sqlite3* m_db{nullptr};
    QString m_vaultPath;

    QFileSystemWatcher* m_watcher{nullptr};
    QTimer* m_rescanDebounceTimer{nullptr};

    std::atomic<std::uint64_t> m_generation{0};
    std::atomic<bool> m_abortRequested{false};
    QVector<QFuture<void>> m_activeScans;
};
