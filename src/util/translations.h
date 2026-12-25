#pragma once

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QList>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QTranslator>
#include <QtDebug>

#include "preferences/usersettings.h"

namespace mixxx {

/// Mixxed-er is built from the Mixxx sources. This translator is installed on
/// top of the regular ones and shows our name where a message talks about the
/// running application. Messages about the Mixxx project itself (credits,
/// trademark, manual, wiki, links) are left alone.
class BrandingTranslator : public QTranslator {
  public:
    using QTranslator::QTranslator;

    void addSource(const QTranslator* pTranslator) {
        m_sources.prepend(pTranslator);
    }

    bool isEmpty() const override {
        return false;
    }

    QString translate(const char* pContext,
            const char* pSourceText,
            const char* pDisambiguation = nullptr,
            int n = -1) const override {
        const QString source = QString::fromUtf8(pSourceText);
        if (!source.contains(kUpstreamName)) {
            return QString();
        }
        for (const QString& phrase : kUpstreamPhrases) {
            if (source.contains(phrase, Qt::CaseInsensitive)) {
                return QString();
            }
        }
        QString translated;
        for (const QTranslator* pTranslator : m_sources) {
            translated = pTranslator->translate(pContext, pSourceText, pDisambiguation, n);
            if (!translated.isEmpty()) {
                break;
            }
        }
        if (translated.isEmpty()) {
            translated = source;
        }
        return translated.replace(kUpstreamName, QStringLiteral("Mixxed-er"));
    }

  private:
    inline static const QString kUpstreamName = QStringLiteral("Mixxx");
    inline static const QStringList kUpstreamPhrases = {
            QStringLiteral("trademark"),
            QStringLiteral("mixxx.org"),
            QStringLiteral("http"),
            QStringLiteral("Mixxx Wiki"),
            QStringLiteral("Mixxx Manual"),
            QStringLiteral("Mixxx User Manual"),
            QStringLiteral("Mixxx Forum"),
            QStringLiteral("Mixxx Community"),
            QStringLiteral("Mixxx Development Team"),
            QStringLiteral("Mixxx DJ Hardware Guide")};

    QList<const QTranslator*> m_sources;
};

class Translations {
  public:
    static void initializeTranslations(UserSettingsPointer pConfig,
            QCoreApplication* pApp,
            const QString& cmdlineLocaleString) {
        auto* pBranding = new BrandingTranslator(pApp);
        loadTranslations(pConfig, pApp, cmdlineLocaleString, pBranding);
        // Installed last, so that it is asked first
        pApp->installTranslator(pBranding);
    }
    Translations() = delete;

  private:
    static void loadTranslations(UserSettingsPointer pConfig,
            QCoreApplication* pApp,
            const QString& cmdlineLocaleString,
            BrandingTranslator* pBranding) {
        const QString translationsPath =
                pConfig->getResourcePath() + QStringLiteral("translations/");

        // Set the default locale, if specified via command line or config
        // file. If neither is the case, the default locale will be the
        // system's locale.
        QString customLocaleString;
        if (!cmdlineLocaleString.isEmpty()) {
            customLocaleString = cmdlineLocaleString;
        } else {
            customLocaleString = pConfig->getValue(
                    ConfigKey("[Config]", "Locale"), QString());
        }

        if (!customLocaleString.isEmpty()) {
            const QLocale customLocale = QLocale(customLocaleString);
            // If the customLocaleString is not a valid locale, Qt will
            // automatically use the "C" locale instead. In that case,
            // let's print a warning.
            if (customLocaleString.compare(
                        QStringLiteral("C"), Qt::CaseInsensitive) != 0 &&
                    customLocale.language() == QLocale::C) {
                qWarning() << "Custom locale not found, using 'C' locale "
                              "(check your configuration to avoid this "
                              "warning).";
            }
            QLocale::setDefault(customLocale);
        }
#if defined(__APPLE__) && (QT_VERSION < QT_VERSION_CHECK(6, 2, 0))
        else {
            // Workaround https://github.com/mixxxdj/mixxx/issues/11195 and
            // QTBUG-90971 fixed in Qt 6.2
            const auto sysLocale = QLocale::system();
            QLocale::setDefault(QLocale(sysLocale.language(), sysLocale.country()));
        }
#endif

        // Constructs a QLocale object initialized with the default locale. If
        // no default locale was set using setDefault(), this locale will be
        // the same as the one returned by system().
        QLocale locale;

        // Do not try to load translations if we're using 'C' locale.
        if (locale.language() == QLocale::C) {
            qDebug() << "Skipping loading of translations because the 'C' locale is used.";
            return;
        }

        // Don't bother loading a translation if the first ui-langauge is
        // English because the interface is already in English. This fixes
        // the case where the user's install of Qt doesn't have an explicit
        // English translation file and the fact that we don't ship a
        // mixxx_en.qm.
        if (locale.language() == QLocale::English &&
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                (locale.territory() == QLocale::UnitedStates ||
                        locale.territory() == QLocale::AnyCountry)
#else
                (locale.country() == QLocale::UnitedStates ||
                        locale.country() == QLocale::AnyCountry)
#endif
        ) {
            qDebug() << "Skipping loading of translations because the locale is 'en' or 'en_US'.";
            return;
        }
        // Load Qt translations for this locale from the system translation
        // path. This is the lowest precedence QTranslator.
        bool qtFound = installTranslations(pApp,
                locale,
                QStringLiteral("qt"),
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                QLibraryInfo::path(QLibraryInfo::TranslationsPath),
#else
                QLibraryInfo::location(QLibraryInfo::TranslationsPath),
#endif
                false,
                pBranding);

        if (!qtFound) {
            // Alternative, load Qt translations for this locale from the Mixxx translations
            // folder.
            installTranslations(pApp,
                    locale,
                    QStringLiteral("qt"),
                    translationsPath,
                    true,
                    pBranding);
        }

        // Load Mixxx specific translations for this locale from the Mixxx
        // translations folder.
        installTranslations(pApp,
                locale,
                QStringLiteral("mixxx"),
                translationsPath,
                true,
                pBranding);
    }

    static bool installTranslations(QCoreApplication* pApp,
            const QLocale& locale,
            const QString& translation,
            const QString& translationsPath,
            bool warnOnFailure,
            BrandingTranslator* pBranding) {
        QTranslator* pTranslator = new QTranslator(pApp);
        const bool success = pTranslator->load(
                locale, translation, QStringLiteral("_"), translationsPath);
        if (!success) {
            if (warnOnFailure) {
                qWarning()
                        << "Failed to load" << translation << "translations for locale"
                        << locale.name()
                        << "from" << translationsPath;
            }
            delete pTranslator;
            return false;
        }

        qDebug() << "Loaded" << translation << "translations for locale"
                 << locale.name()
                 << "from" << pTranslator->filePath();
        pApp->installTranslator(pTranslator);
        pBranding->addSource(pTranslator);
        return true;
    }
};

}  // namespace mixxx
