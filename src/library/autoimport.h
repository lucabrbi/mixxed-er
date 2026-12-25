#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTimer>

#include "preferences/usersettings.h"
#include "track/trackid.h"

class AnalysisFeature;
class QSqlDatabase;
class TrackCollectionManager;

namespace mixxx {

struct FolderChange {
    QString path;
    bool isDir = false;
    /// Created, renamed, moved or deleted, not only written to
    bool appearedOrGone = false;
};

/// Reports changes in folders and everything below them. Does nothing on
/// systems other than macOS.
class FolderWatcher : public QObject {
    Q_OBJECT
  public:
    explicit FolderWatcher(QObject* pParent = nullptr);
    ~FolderWatcher() override;

    /// Replaces the watched folders
    void watch(const QStringList& folders);
    const QStringList& folders() const {
        return m_folders;
    }

  signals:
    void changed(const QList<mixxx::FolderChange>& changes);

  private:
    void stop();

    QStringList m_folders;
    void* m_pStream;
};

/// Collects changed audio files until they have stopped growing, so that a
/// song that is still being copied isn't added half-finished.
class PendingFiles {
  public:
    explicit PendingFiles(const QRegularExpression& audioFileNames);

    /// Returns true if any of the changes is about a song or a folder
    bool add(const QList<FolderChange>& changes);

    /// Call this repeatedly, with a pause in between. Returns true and forgets
    /// all files once none of them changed since the previous call.
    bool settled();

    bool isEmpty() const {
        return m_files.isEmpty();
    }

  private:
    struct State {
        qint64 size = -1;
        QDateTime modified;
        bool operator==(const State& other) const {
            return size == other.size && modified == other.modified;
        }
    };

    const QRegularExpression m_audioFileNames;
    QHash<QString, State> m_files;
};

/// Keeps the library up to date without the user having to do anything: songs
/// that turn up in the library folders are added and analyzed.
class AutoImport : public QObject {
    Q_OBJECT
  public:
    AutoImport(QObject* pParent,
            UserSettingsPointer pConfig,
            TrackCollectionManager* pTrackCollectionManager,
            AnalysisFeature* pAnalysisFeature);

    /// Returns true if the library should be scanned now to find what has
    /// changed since the last time.
    bool start();

    /// Songs that are present, but haven't been analyzed yet, newest first
    static QList<TrackId> tracksToAnalyze(const QSqlDatabase& database, bool waveformsAreSaved);

  private slots:
    void slotFoldersChanged(const QList<mixxx::FolderChange>& changes);
    void slotCheckPending();
    void slotScanStarted();
    void slotScanFinished();
    void slotAnalyze();

  private:
    bool isEnabled() const;
    void addDownloadsFolderOnce();
    void updateWatchedFolders();

    const UserSettingsPointer m_pConfig;
    TrackCollectionManager* const m_pTrackCollectionManager;
    AnalysisFeature* const m_pAnalysisFeature;

    FolderWatcher m_watcher;
    PendingFiles m_pending;
    QTimer m_pendingTimer;
    QTimer m_analyzeTimer;
    /// Songs that can't be analyzed are tried once per session
    QSet<TrackId> m_alreadyQueued;
    bool m_scanning;
};

} // namespace mixxx
