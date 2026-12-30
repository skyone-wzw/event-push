// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "AppContainer.h"
#include "data/prefs/AppPreferences.h"
#include "push/NotificationHelper.h"
#include "push/UnifiedPushManager.h"
#include "ui/controllers/AppController.h"
#include "ui/controllers/SettingsController.h"
#include "ui/controllers/SetupController.h"

#include <KDBusService>

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTimer>

namespace {

constexpr int kBackgroundIdleGraceMs = 60'000;

void showAndRaiseWindow(QQuickWindow *window, const QString &xdgToken)
{
    if (!window) {
        return;
    }
    if (!xdgToken.isEmpty()) {
        qputenv("XDG_ACTIVATION_TOKEN", xdgToken.toUtf8());
    }
    if (!window->isVisible()) {
        window->show();
    }
    if (window->windowStates() & Qt::WindowMinimized) {
        window->showNormal();
    }
    window->raise();
    window->requestActivate();
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationDomain(QStringLiteral("skyone.dev"));
    QCoreApplication::setApplicationName(QStringLiteral("eventpush"));
    QCoreApplication::setApplicationVersion(QStringLiteral(EVENTPUSH_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("dev.skyone.eventpush"));
    QGuiApplication::setWindowIcon(
        QIcon::fromTheme(QStringLiteral("dev.skyone.eventpush"),
                         QIcon(QStringLiteral(":/icons/dev.skyone.eventpush.svg"))));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("EventPush 通知客户端"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption backgroundOption(
        QStringLiteral("background"),
        QStringLiteral("在后台启动，不主动显示主窗口"));
    parser.addOption(backgroundOption);
    parser.process(app);

    const bool startedInBackground = parser.isSet(backgroundOption);

    // Claim dev.skyone.eventpush on Session D-Bus. Duplicate launches notify the
    // running primary instance via activateRequested() and exit immediately.
    KDBusService dbusService(KDBusService::Unique);

    // Window close / background lifetime is managed explicitly below.
    app.setQuitOnLastWindowClosed(false);

    // Initialize DB, preferences, event handlers, and KUnifiedPush::Connector BEFORE
    // entering app.exec() so /org/unifiedpush/Connector is exported before any queued
    // D-Bus activation call is dispatched.
    EventPush::AppContainer container;
    EventPush::AppController appController(&container);
    EventPush::SetupController setupController(&container);
    EventPush::SettingsController settingsController(&container);

    QObject::connect(&settingsController,
                     &EventPush::SettingsController::feedbackMessage,
                     &appController,
                     &EventPush::AppController::showToast);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appController"), &appController);
    engine.rootContext()->setContextProperty(QStringLiteral("setupController"), &setupController);
    engine.rootContext()->setContextProperty(QStringLiteral("settingsController"), &settingsController);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

    engine.loadFromModule(QStringLiteral("EventPush"), QStringLiteral("Main"));

    QQuickWindow *mainWindow = nullptr;
    if (!engine.rootObjects().isEmpty()) {
        mainWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    }

    QTimer backgroundExitTimer;
    backgroundExitTimer.setSingleShot(true);
    backgroundExitTimer.setInterval(kBackgroundIdleGraceMs);

    auto refreshBackgroundExitTimer = [&]() {
        if (!startedInBackground
            || container.preferences->config().minimizeToTray
            || (mainWindow && mainWindow->isVisible())
            || container.notificationHelper->activeCount() > 0) {
            backgroundExitTimer.stop();
            return;
        }
        backgroundExitTimer.start();
    };

    QObject::connect(&backgroundExitTimer, &QTimer::timeout, &app, [&]() {
        if (!container.preferences->config().minimizeToTray
            && (!mainWindow || !mainWindow->isVisible())
            && container.notificationHelper->activeCount() == 0) {
            app.quit();
        }
    });

    QObject::connect(container.pushManager,
                     &EventPush::UnifiedPushManager::messageProcessed,
                     &app,
                     refreshBackgroundExitTimer);

    QObject::connect(container.notificationHelper,
                     &EventPush::NotificationHelper::activeCountChanged,
                     &app,
                     [&](int) { refreshBackgroundExitTimer(); });

    QObject::connect(container.preferences,
                     &EventPush::AppPreferences::configChanged,
                     &app,
                     refreshBackgroundExitTimer);

    QObject::connect(&appController,
                     &EventPush::AppController::showWindowRequested,
                     &app,
                     [&](const QString &xdgToken) {
                         backgroundExitTimer.stop();
                         showAndRaiseWindow(mainWindow, xdgToken);
                     });

    QObject::connect(&appController,
                     &EventPush::AppController::toggleWindowRequested,
                     &app,
                     [&]() {
                         if (mainWindow && mainWindow->isVisible() && mainWindow->isActive()) {
                             mainWindow->hide();
                         } else {
                             backgroundExitTimer.stop();
                             showAndRaiseWindow(mainWindow, {});
                         }
                     });

    QObject::connect(&appController,
                     &EventPush::AppController::hideWindowRequested,
                     &app,
                     [&]() {
                         if (mainWindow) {
                             mainWindow->hide();
                         }
                     });

    QObject::connect(&appController,
                     &EventPush::AppController::quitRequested,
                     &app,
                     &QCoreApplication::quit);

    QObject::connect(container.notificationHelper,
                     &EventPush::NotificationHelper::notificationActivated,
                     &app,
                     [&](int eventType,
                         const QString &eventId,
                         const QString &xdgToken) {
                         backgroundExitTimer.stop();
                         appController.openDeepLink(eventType, eventId);
                         showAndRaiseWindow(mainWindow, xdgToken);
                     });

    QObject::connect(&dbusService,
                     &KDBusService::activateRequested,
                     &app,
                     [&](const QStringList &arguments, const QString &) {
                         if (!arguments.contains(QStringLiteral("--background"))) {
                             backgroundExitTimer.stop();
                             showAndRaiseWindow(mainWindow, {});
                         }
                     });

    if (mainWindow) {
        if (!startedInBackground) {
            mainWindow->show();
        } else {
            mainWindow->hide();
            refreshBackgroundExitTimer();
        }
    }

    return app.exec();
}
