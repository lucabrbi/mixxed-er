#include "library/autoimport.h"

#include <gtest/gtest.h>

#include <QFile>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "library/dao/analysisdao.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "sources/soundsourceproxy.h"
#include "test/librarytest.h"
#include "track/track.h"

namespace {

using mixxx::AutoImport;
using mixxx::FolderChange;
using mixxx::PendingFiles;

FolderChange newFile(const QString& path) {
    return {path, false, true};
}

FolderChange newFolder(const QString& path) {
    return {path, true, true};
}

class PendingFilesTest : public testing::Test {
  protected:
    void write(const QString& path, const QByteArray& data) {
        QFile file(path);
        ASSERT_TRUE(file.open(QIODevice::Append));
        file.write(data);
    }

    PendingFiles m_pending{QRegularExpression(
            QStringLiteral("\\.(mp3|mp4|wav)$"), QRegularExpression::CaseInsensitiveOption)};
};

TEST_F(PendingFilesTest, OnlySongsAndFoldersMatter) {
    EXPECT_TRUE(m_pending.add({newFile("/Music/Song.MP3")}));
    EXPECT_TRUE(m_pending.add({newFolder("/Music/New album")}));

    EXPECT_FALSE(m_pending.add({newFile("/Music/cover.jpg")}));
    EXPECT_FALSE(m_pending.add({newFile("/Music/Song.mp3.crdownload")}));
    EXPECT_FALSE(m_pending.add({newFile("/Music/._Song.mp3")}));
    EXPECT_FALSE(m_pending.add({newFile("/Music/Song.mp3.download/Song.mp3")}));
    EXPECT_FALSE(m_pending.add({newFolder("/Music/Song.mp3.download")}));
    EXPECT_FALSE(m_pending.add({newFile("/Music/Project.logicx/take.wav")}));
    EXPECT_FALSE(m_pending.add({newFile("/Music/Footage.mp4")}));
    EXPECT_TRUE(m_pending.add({newFile("/Music/Song.stem.mp4")}));
    // Only written to, for example by saving its metadata
    EXPECT_FALSE(m_pending.add({{"/Music/Song.mp3", false, false}}));
}

TEST_F(PendingFilesTest, WaitsUntilTheFileIsComplete) {
    QTemporaryDir dir;
    const QString path = dir.filePath("Song.mp3");
    write(path, "abc");
    // The temporary folder can have a name that would be ignored
    ASSERT_FALSE(dir.path().contains("/."));
    ASSERT_TRUE(m_pending.add({newFile(path)}));

    EXPECT_FALSE(m_pending.settled());
    write(path, "def");
    EXPECT_FALSE(m_pending.settled());
    EXPECT_FALSE(m_pending.isEmpty());
    EXPECT_TRUE(m_pending.settled());
    EXPECT_TRUE(m_pending.isEmpty());
}

TEST_F(PendingFilesTest, DeletedFileSettles) {
    ASSERT_TRUE(m_pending.add({newFile("/does/not/exist.mp3")}));
    EXPECT_FALSE(m_pending.settled());
    EXPECT_TRUE(m_pending.settled());
}

class AutoImportTest : public LibraryTest {
  protected:
    TrackId addSong(const QString& fileName) {
        const auto pTrack = getOrAddTrackByLocation(getTestDir().filePath(fileName));
        return pTrack ? pTrack->getId() : TrackId();
    }

    void exec(const QString& statement) {
        QSqlQuery query(dbConnection());
        ASSERT_TRUE(query.exec(statement)) << statement.toStdString();
    }
};

TEST_F(AutoImportTest, FindsSongsThatAreNotAnalyzed) {
    const TrackId analyzed = addSong("id3-test-data/TOAL_TPE2.mp3");
    const TrackId older = addSong("id3-test-data/artist.mp3");
    const TrackId newer = addSong("id3-test-data/free_mode_garbage.mp3");
    const TrackId hidden = addSong("sine-30.wav");
    const TrackId missing = addSong("id3-test-data/empty.mp3");
    ASSERT_TRUE(analyzed.isValid() && older.isValid() && newer.isValid() &&
            hidden.isValid() && missing.isValid());

    exec(QStringLiteral("INSERT INTO track_analysis (track_id,type,version) VALUES (%1,%2,'x')")
                    .arg(analyzed.toString(), QString::number(AnalysisDao::TYPE_WAVEFORM)));
    // The small overview alone isn't enough
    exec(QStringLiteral("INSERT INTO track_analysis (track_id,type,version) VALUES (%1,%2,'x')")
                    .arg(older.toString(), QString::number(AnalysisDao::TYPE_WAVESUMMARY)));
    exec(QStringLiteral("UPDATE library SET mixxx_deleted=1 WHERE id=%1").arg(hidden.toString()));
    exec(QStringLiteral("UPDATE track_locations SET fs_deleted=1 WHERE id="
                        "(SELECT location FROM library WHERE id=%1)")
                    .arg(missing.toString()));

    EXPECT_EQ(AutoImport::tracksToAnalyze(dbConnection(), true),
            (QList<TrackId>{newer, older}));

    // Without saved waveforms the tempo tells whether a song has been analyzed
    exec(QStringLiteral("UPDATE library SET bpm=0"));
    exec(QStringLiteral("UPDATE library SET bpm=120 WHERE id=%1").arg(newer.toString()));
    EXPECT_EQ(AutoImport::tracksToAnalyze(dbConnection(), false),
            (QList<TrackId>{older, analyzed}));
}

} // namespace
