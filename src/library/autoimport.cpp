#include "library/autoimport.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QStandardPaths>

#ifdef Q_OS_MACOS
#include <CoreServices/CoreServices.h>
#include <dispatch/dispatch.h>
#endif

#include "analyzer/analyzerscheduledtrack.h"
#include "control/controlobject.h"
#include "library/analysis/analysisfeature.h"
#include "library/dao/analysisdao.h"
#include "library/library_prefs.h"
#include "library/scanner/scannerutil.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "moc_autoimport.cpp"
#include "sources/soundsourceproxy.h"
#include "util/db/fwdsqlquery.h"
#include "util/fileinfo.h"
#include "util/logger.h"
#include "util/sandbox.h"

namespace mixxx {

namespace {

const Logger kLogger("AutoImport");

constexpr int kSettleMillis = 2000;
constexpr int kRetryWhileRecordingMillis = 10000;
constexpr int kAnalyzeDelayMillis = 1000;

const ConfigKey kDownloadsAddedConfigKey(
        QStringLiteral("[Library]"), QStringLiteral("AutoImportDownloadsAdded"));

bool isRecording() {
    return ControlObject::get(ConfigKey(
                   QStringLiteral("[Recording]"), QStringLiteral("status"))) > 0;
}

#ifdef Q_OS_MACOS
void folderChangedCallback(ConstFSEventStreamRef,
        void* pContext,
        size_t count,
        void* pPaths,
        const FSEventStreamEventFlags flags[],
        const FSEventStreamEventId[]) {
    constexpr FSEventStreamEventFlags kAppearedOrGone =
            kFSEventStreamEventFlagItemCreated |
            kFSEventStreamEventFlagItemRemoved |
            kFSEventStreamEventFlagItemRenamed;
    const auto paths = static_cast<CFArrayRef>(pPaths);
    QList<FolderChange> changes;
    changes.reserve(static_cast<int>(count));
    for (size_t i = 0; i < count; ++i) {
        // Too much has happened to report it one by one
        const bool unknown = flags[i] & kFSEventStreamEventFlagMustScanSubDirs;
        FolderChange change;
        change.path = QString::fromCFString(static_cast<CFStringRef>(
                CFArrayGetValueAtIndex(paths, static_cast<CFIndex>(i))));
        change.isDir = unknown || (flags[i] & kFSEventStreamEventFlagItemIsDir);
        change.appearedOrGone = unknown || (flags[i] & kAppearedOrGone);
        changes.append(change);
    }
    emit static_cast<FolderWatcher*>(pContext)->changed(changes);
}
#endif

} // namespace

FolderWatcher::FolderWatcher(QObject* pParent)
        : QObject(pParent),
          m_pStream(nullptr) {
}

FolderWatcher::~FolderWatcher() {
    stop();
}

void FolderWatcher::watch(const QStringList& folders) {
    stop();
    m_folders = folders;
#ifdef Q_OS_MACOS
    if (folders.isEmpty()) {
        return;
    }
    FSEventStreamContext context = {0, this, nullptr, nullptr, nullptr};
    const CFMutableArrayRef paths = CFArrayCreateMutable(
            kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (const QString& folder : folders) {
        const CFStringRef path = folder.toCFString();
        CFArrayAppendValue(paths, path);
        CFRelease(path);
    }
    const FSEventStreamRef pStream = FSEventStreamCreate(kCFAllocatorDefault,
            &folderChangedCallback,
            &context,
            paths,
            kFSEventStreamEventIdSinceNow,
            1.0, // seconds
            kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagUseCFTypes);
    CFRelease(paths);
    if (!pStream) {
        kLogger.warning() << "Can't watch" << folders;
        return;
    }
    FSEventStreamSetDispatchQueue(pStream, dispatch_get_main_queue());
    if (!FSEventStreamStart(pStream)) {
        kLogger.warning() << "Can't start watching" << folders;
        FSEventStreamInvalidate(pStream);
        FSEventStreamRelease(pStream);
        return;
    }
    m_pStream = pStream;
#endif
}

void FolderWatcher::stop() {
#ifdef Q_OS_MACOS
    if (m_pStream) {
        const auto pStream = static_cast<FSEventStreamRef>(m_pStream);
        FSEventStreamStop(pStream);
        FSEventStreamInvalidate(pStream);
        FSEventStreamRelease(pStream);
        m_pStream = nullptr;
    }
#endif
}

PendingFiles::PendingFiles(const QRegularExpression& audioFileNames)
        : m_audioFileNames(audioFileNames) {
}

bool PendingFiles::add(const QList<FolderChange>& changes) {
    bool added = false;
    for (const FolderChange& change : changes) {
        if (!change.appearedOrGone) {
            // New files are checked until they stop growing, and changes in
            // files that have been in the library before don't matter.
            continue;
        }
        const QStringList parts = change.path.split(QChar('/'), Qt::SkipEmptyParts);
        if (parts.isEmpty() ||
                std::any_of(parts.cbegin(), parts.cend(), [](const QString& part) {
                    return part.startsWith(QChar('.')) || ScannerUtil::isIgnoredFolder(part);
                })) {
            continue;
        }
        if (!change.isDir &&
                (!m_audioFileNames.match(parts.last()).hasMatch() ||
                        ScannerUtil::isVideo(parts.last()))) {
            continue;
        }
        m_files.insert(change.path, State());
        added = true;
    }
    return added;
}

bool PendingFiles::settled() {
    bool changed = false;
    for (auto it = m_files.begin(); it != m_files.end(); ++it) {
        State state;
        const QFileInfo fileInfo(it.key());
        if (fileInfo.exists()) {
            state.size = fileInfo.isDir() ? 0 : fileInfo.size();
            state.modified = fileInfo.lastModified();
        } else {
            state.size = 0;
        }
        if (!(state == it.value())) {
            it.value() = state;
            changed = true;
        }
    }
    if (changed) {
        return false;
    }
    m_files.clear();
    return true;
}

AutoImport::AutoImport(QObject* pParent,
        UserSettingsPointer pConfig,
        TrackCollectionManager* pTrackCollectionManager,
        AnalysisFeature* pAnalysisFeature)
        : QObject(pParent),
          m_pConfig(pConfig),
          m_pTrackCollectionManager(pTrackCollectionManager),
          m_pAnalysisFeature(pAnalysisFeature),
          m_pending(SoundSourceProxy::getSupportedFileNamesRegex()),
          m_scanning(false) {
    m_pendingTimer.setSingleShot(true);
    m_analyzeTimer.setSingleShot(true);
    connect(&m_pendingTimer, &QTimer::timeout, this, &AutoImport::slotCheckPending);
    connect(&m_analyzeTimer, &QTimer::timeout, this, &AutoImport::slotAnalyze);
    connect(&m_watcher, &FolderWatcher::changed, this, &AutoImport::slotFoldersChanged);
    connect(m_pTrackCollectionManager,
            &TrackCollectionManager::libraryScanStarted,
            this,
            &AutoImport::slotScanStarted);
    connect(m_pTrackCollectionManager,
            &TrackCollectionManager::libraryScanFinished,
            this,
            &AutoImport::slotScanFinished);
}

bool AutoImport::isEnabled() const {
    return m_pConfig->getValue(library::prefs::kAutoImportConfigKey, true);
}

bool AutoImport::start() {
    if (isEnabled()) {
        addDownloadsFolderOnce();
    }
    updateWatchedFolders();
    return isEnabled();
}

/// Most songs arrive in the Downloads folder. It is only added once, so it
/// stays away if the user removes it from the library.
void AutoImport::addDownloadsFolderOnce() {
    if (m_pConfig->getValue(kDownloadsAddedConfigKey, false)) {
        return;
    }
    // The canonical path, because the sandbox has its own link to this folder
    const QString path = QFileInfo(QStandardPaths::writableLocation(
                                           QStandardPaths::DownloadLocation))
                                 .canonicalFilePath();
    if (path.isEmpty()) {
        return;
    }
    m_pConfig->setValue(kDownloadsAddedConfigKey, true);
    const auto rootDirs = m_pTrackCollectionManager->internalCollection()->loadRootDirs();
    for (const FileInfo& rootDir : rootDirs) {
        const QString rootPath = rootDir.location();
        if (path == rootPath || path.startsWith(rootPath + QChar('/'))) {
            return;
        }
    }
    Sandbox::createSecurityTokenForDir(QDir(path));
    if (m_pTrackCollectionManager->addDirectory(FileInfo(path)) !=
            DirectoryDAO::AddResult::Ok) {
        kLogger.warning() << "Can't add" << path << "to the library";
    }
}

void AutoImport::updateWatchedFolders() {
    QStringList folders;
    const auto rootDirs = m_pTrackCollectionManager->internalCollection()->loadRootDirs();
    for (const FileInfo& rootDir : rootDirs) {
        folders.append(rootDir.location());
    }
    if (folders != m_watcher.folders()) {
        kLogger.info() << "Watching" << folders;
        m_watcher.watch(folders);
    }
}

void AutoImport::slotFoldersChanged(const QList<FolderChange>& changes) {
    if (isEnabled() && m_pending.add(changes)) {
        m_pendingTimer.start(kSettleMillis);
    }
}

void AutoImport::slotCheckPending() {
    if (!isEnabled() || m_pending.isEmpty()) {
        return;
    }
    if (isRecording()) {
        // The recording itself is a growing file in the music folder
        m_pendingTimer.start(kRetryWhileRecordingMillis);
        return;
    }
    if (m_scanning || !m_pending.settled()) {
        m_pendingTimer.start(kSettleMillis);
        return;
    }
    m_pTrackCollectionManager->startLibraryQuietScan();
}

void AutoImport::slotScanStarted() {
    m_scanning = true;
}

void AutoImport::slotScanFinished() {
    m_scanning = false;
    // Folders may have been added or removed in the preferences
    updateWatchedFolders();
    if (isEnabled()) {
        m_analyzeTimer.start(kAnalyzeDelayMillis);
    }
}

void AutoImport::slotAnalyze() {
    if (isRecording()) {
        m_analyzeTimer.start(kRetryWhileRecordingMillis);
        return;
    }
    const bool waveformsAreSaved =
            m_pConfig->getValue(ConfigKey(QStringLiteral("[Library]"),
                                        QStringLiteral("EnableWaveformCaching")),
                    true) &&
            m_pConfig->getValue(ConfigKey(QStringLiteral("[Library]"),
                                        QStringLiteral("EnableWaveformGenerationWithAnalysis")),
                    true);
    QList<TrackId> trackIds = tracksToAnalyze(
            m_pTrackCollectionManager->internalCollection()->database(), waveformsAreSaved);
    trackIds.removeIf([this](const TrackId& trackId) {
        return m_alreadyQueued.contains(trackId);
    });
    if (trackIds.isEmpty()) {
        return;
    }
    QList<AnalyzerScheduledTrack> tracks;
    tracks.reserve(trackIds.size());
    for (const TrackId& trackId : std::as_const(trackIds)) {
        tracks.append(trackId);
    }
    if (!m_pAnalysisFeature->analyzeTracksInBackground(tracks)) {
        // The user interface isn't ready yet
        m_analyzeTimer.start(kAnalyzeDelayMillis);
        return;
    }
    kLogger.info() << "Analyzing" << tracks.size() << "new songs";
    for (const TrackId& trackId : std::as_const(trackIds)) {
        m_alreadyQueued.insert(trackId);
    }
}

// static
QList<TrackId> AutoImport::tracksToAnalyze(
        const QSqlDatabase& database, bool waveformsAreSaved) {
    // Every analyzed song has a waveform, even if it has no beat
    const QString notAnalyzed = waveformsAreSaved
            ? QStringLiteral("library.id NOT IN (SELECT track_id FROM %1 WHERE type=%2)")
                      .arg(AnalysisDao::s_analysisTableName,
                              QString::number(AnalysisDao::TYPE_WAVEFORM))
            : QStringLiteral("(library.bpm IS NULL OR library.bpm<=0)");
    FwdSqlQuery query(database,
            QStringLiteral("SELECT library.id FROM library "
                           "INNER JOIN track_locations ON library.location=track_locations.id "
                           "WHERE library.mixxx_deleted=0 AND track_locations.fs_deleted=0 "
                           "AND %1 ORDER BY library.id DESC")
                    .arg(notAnalyzed));
    QList<TrackId> trackIds;
    if (!query.isPrepared() || !query.execPrepared()) {
        return trackIds;
    }
    while (query.next()) {
        trackIds.append(TrackId(query.fieldValue(0)));
    }
    return trackIds;
}

} // namespace mixxx
