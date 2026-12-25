#pragma once

// Development helper, only compiled with -DMIXXED_ER_SNAPSHOT=ON.
//
// Runs a small script against the running app and renders the main window to
// PNG files, so that skins and controls can be checked without a visible
// screen. The script path is read from the environment variable
// MIXXED_ER_SCRIPT. One command per line:
//
//   wait 500                       milliseconds
//   set [Channel1],play 1          set a control
//   get [Channel1],play            print a control
//   load [Channel1] /path/to.wav   load a file onto a deck
//   size 1440 900                  resize the main window
//   click ObjectName 0             left click the n-th visible widget
//   rclick ObjectName 0            right click it
//   text ObjectName 0 some words   type into a line edit
//   tree some words                activate a sidebar item by its label
//   dump                           print the geometry of all named widgets
//   focus                          treat the main window as the active one,
//                                  without taking the focus from other apps
//   shot /path/to.png              render the main window
//   quit                           print "done"; the caller stops the app

#include <QApplication>
#include <QFile>
#include <QLineEdit>
#include <QMainWindow>
#include <QMouseEvent>
#include <QOpenGLWindow>
#include <QPainter>
#include <QTextStream>
#include <QTimer>
#include <QScrollBar>
#include <QTableView>
#include <QTreeView>
#include <qpa/qwindowsysteminterface.h>

#include "control/controlobject.h"
#include "coreservices.h"
#include "mixer/playermanager.h"
#include "widget/wglwidget.h"

class SnapshotHarness : public QObject {
  public:
    SnapshotHarness(QMainWindow* pWindow, mixxx::CoreServices* pCore)
            : QObject(pWindow), m_pWindow(pWindow), m_pCore(pCore) {
        QFile file(qEnvironmentVariable("MIXXED_ER_SCRIPT"));
        if (file.open(QIODevice::ReadOnly)) {
            m_lines = QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts);
            QTimer::singleShot(1500, this, [this] { next(); });
        }
    }

  private:
    static void say(const QString& text) {
        QTextStream(stderr) << "HARNESS " << text << Qt::endl;
    }
    static ConfigKey key(const QString& s) {
        const int comma = s.lastIndexOf(',');
        return ConfigKey(s.left(comma), s.mid(comma + 1));
    }
    QWidget* widget(const QString& name, int index) const {
        for (QWidget* pTop : QApplication::topLevelWidgets()) {
            for (QWidget* pWidget : pTop->findChildren<QWidget*>(name)) {
                if (pWidget->isVisible() && index-- == 0) {
                    return pWidget;
                }
            }
        }
        say(QStringLiteral("no visible widget ") + name);
        return nullptr;
    }
    static void click(QWidget* pWidget, Qt::MouseButton button) {
        const QPointF pos = QRectF(pWidget->rect()).center();
        const QPointF global = pWidget->mapToGlobal(pos);
        QMouseEvent press(QEvent::MouseButtonPress, pos, global, button, button, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,
                pos,
                global,
                button,
                Qt::NoButton,
                Qt::NoModifier);
        QApplication::sendEvent(pWidget, &press);
        QApplication::sendEvent(pWidget, &release);
    }
    static bool activateItem(QTreeView* pTree, const QModelIndex& parent, const QString& label) {
        const auto* pModel = pTree->model();
        for (int row = 0; row < pModel->rowCount(parent); ++row) {
            const QModelIndex index = pModel->index(row, 0, parent);
            if (index.data().toString().startsWith(label)) {
                pTree->setExpanded(parent, true);
                pTree->scrollTo(index);
                pTree->setCurrentIndex(index);
                QMetaObject::invokeMethod(pTree, "pressed", Q_ARG(QModelIndex, index));
                QMetaObject::invokeMethod(pTree, "clicked", Q_ARG(QModelIndex, index));
                return true;
            }
            if (activateItem(pTree, index, label)) {
                return true;
            }
        }
        return false;
    }
    void shot(const QString& path) {
        QPixmap pixmap = m_pWindow->grab();
        QPainter painter(&pixmap);
        for (QWidget* pWidget : m_pWindow->findChildren<QWidget*>()) {
            auto* pGl = dynamic_cast<WGLWidget*>(pWidget);
            if (pGl && pGl->isVisible() && pGl->getOpenGLWindow()) {
                const QImage image = pGl->getOpenGLWindow()->grabFramebuffer();
                painter.drawImage(QRect(pGl->mapTo(m_pWindow, QPoint()), pGl->size()), image);
            }
        }
        painter.end();
        say(QStringLiteral("shot %1 %2").arg(path).arg(pixmap.save(path)));
    }
    void next() {
        if (m_lines.isEmpty()) {
            return;
        }
        const QString line = m_lines.takeFirst().trimmed();
        const QString cmd = line.section(' ', 0, 0);
        const QString a = line.section(' ', 1, 1);
        const QString rest = line.section(' ', 2);
        int delay = 0;
        if (cmd == "wait") {
            delay = a.toInt();
        } else if (cmd == "set") {
            if (ControlObject::exists(key(a))) {
                ControlObject::set(key(a), rest.toDouble());
            } else {
                say(QStringLiteral("no control ") + a);
            }
        } else if (cmd == "get") {
            say(QStringLiteral("%1 = %2").arg(a).arg(ControlObject::get(key(a))));
        } else if (cmd == "load") {
            m_pCore->getPlayerManager()->slotLoadLocationToPlayer(rest, a, false);
        } else if (cmd == "focus") {
            QWindowSystemInterface::handleFocusWindowChanged<
                    QWindowSystemInterface::SynchronousDelivery>(m_pWindow->windowHandle());
        } else if (cmd == "size") {
            m_pWindow->showNormal();
            m_pWindow->resize(a.toInt(), rest.toInt());
        } else if (cmd == "click" || cmd == "rclick") {
            if (QWidget* pWidget = widget(a, rest.toInt())) {
                click(pWidget, cmd == "click" ? Qt::LeftButton : Qt::RightButton);
            }
        } else if (cmd == "text") {
            auto* pEdit = qobject_cast<QLineEdit*>(widget(a, rest.section(' ', 0, 0).toInt()));
            if (pEdit) {
                pEdit->setText(rest.section(' ', 1));
            }
        } else if (cmd == "tree") {
            bool found = false;
            for (QTreeView* pTree : m_pWindow->findChildren<QTreeView*>()) {
                found = found || activateItem(pTree, {}, line.section(' ', 1));
            }
            say(QStringLiteral("tree %1 %2").arg(line.section(' ', 1)).arg(found));
        } else if (cmd == "dump") {
            for (QWidget* pWidget : m_pWindow->findChildren<QWidget*>()) {
                if (!pWidget->objectName().isEmpty() && pWidget->isVisible()) {
                    const QRect r(pWidget->mapTo(m_pWindow, QPoint()), pWidget->size());
                    say(QStringLiteral("%1 %2 %3,%4 %5x%6")
                                    .arg(pWidget->metaObject()->className(), pWidget->objectName())
                                    .arg(r.x())
                                    .arg(r.y())
                                    .arg(r.width())
                                    .arg(r.height()));
                }
            }
        } else if (cmd == "row" || cmd == "list") {
            // "row <n>" selects a song, "list" tells what the visible song list shows
            for (QTableView* pTable : m_pWindow->findChildren<QTableView*>()) {
                if (!pTable->isVisible() || !pTable->model() || pTable->model()->columnCount() < 5) {
                    continue;
                }
                if (cmd == "row") {
                    pTable->selectRow(a.toInt());
                    pTable->setCurrentIndex(pTable->model()->index(a.toInt(), 1));
                }
                QString text;
                for (int column = 0; column < pTable->model()->columnCount(); ++column) {
                    if (!pTable->isColumnHidden(column)) {
                        text += pTable->currentIndex().siblingAtColumn(column).data().toString() + '|';
                    }
                }
                say(QStringLiteral("list rows=%1 current=%2 selected=%3 scroll=%4 %5")
                                .arg(pTable->model()->rowCount())
                                .arg(pTable->currentIndex().row())
                                .arg(pTable->selectionModel()->selectedRows().size())
                                .arg(pTable->verticalScrollBar()->value())
                                .arg(text));
            }
            for (QWidget* pTop : QApplication::topLevelWidgets()) {
                if (pTop->isVisible() && pTop != m_pWindow) {
                    say(QStringLiteral("window ") + pTop->metaObject()->className() + ' ' + pTop->windowTitle());
                }
            }
        } else if (cmd == "shot") {
            shot(line.section(' ', 1));
        } else if (cmd == "quit") {
            say(QStringLiteral("done"));
            return;
        }
        QTimer::singleShot(delay, this, [this] { next(); });
    }

    QMainWindow* m_pWindow;
    mixxx::CoreServices* m_pCore;
    QStringList m_lines;
};
