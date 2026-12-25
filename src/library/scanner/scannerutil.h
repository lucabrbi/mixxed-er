#pragma once

#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>
#include <algorithm>

// Library scanner utility methods.
class ScannerUtil {
  public:
    static QStringList getDirectoryBlacklist() {
        QStringList blacklist;
        // The "Album Artwork" folder within iTunes stores album art.  It has
        // hundreds of subfolders but no audio files. We put this folder on a
        // blacklist. On Windows, the iTunes folder is contained within the
        // standard music folder.
        QString iTunesArtFolder = QDir::toNativeSeparators(
            QStandardPaths::writableLocation(QStandardPaths::MusicLocation) +
            "/iTunes/Album Artwork");
        blacklist << iTunesArtFolder;
#ifdef __WINDOWS__
        // Blacklist the _Serato_ directory that pollutes "My Music" on Windows.
        QString seratoDir = QDir::toNativeSeparators(
            QStandardPaths::writableLocation(QStandardPaths::MusicLocation) +
            "/_Serato_");
        blacklist << seratoDir;
#endif
        return blacklist;
    }

    /// Folders that look like one file in the Finder. They contain unfinished
    /// downloads or the parts of an app or project, but no songs.
    static bool isIgnoredFolder(const QString& name) {
        static const QStringList kSuffixes = {
                QStringLiteral(".download"),
                QStringLiteral(".app"),
                QStringLiteral(".band"),
                QStringLiteral(".logicx"),
        };
        return std::any_of(kSuffixes.cbegin(), kSuffixes.cend(), [&name](const QString& suffix) {
            return name.endsWith(suffix, Qt::CaseInsensitive);
        });
    }

    /// The sound of a video can be played, but footage doesn't belong in a music
    /// library. Stem files are the exception, they contain only music.
    static bool isVideo(const QString& fileName) {
        static const QRegularExpression kVideo(
                QStringLiteral("(?<!\\.stem)\\.(3g2|3gp2?|3gpp2?|ass|avi|f4v|lrv|m4v|mj2|mjp2|"
                               "mkv|moov|mov|mp4|mpe|mpeg|mpg|qt|qtvr|vob|webm|wmv)$"),
                QRegularExpression::CaseInsensitiveOption);
        return kVideo.match(fileName).hasMatch();
    }

  private:
    ScannerUtil() {}
};
