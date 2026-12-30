// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QObject>
#include <QString>

namespace EventPush {

class AppContainer;

class SetupController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int step READ step NOTIFY stepChanged)
    Q_PROPERTY(QString serverUrl READ serverUrl WRITE setServerUrl NOTIFY serverUrlChanged)
    Q_PROPERTY(QString pairingCode READ pairingCode WRITE setPairingCode NOTIFY pairingCodeChanged)
    Q_PROPERTY(QString deviceName READ deviceName WRITE setDeviceName NOTIFY deviceNameChanged)
    Q_PROPERTY(bool distributorFound READ distributorFound NOTIFY distributorChanged)
    Q_PROPERTY(QString distributorName READ distributorName NOTIFY distributorChanged)
    Q_PROPERTY(QString distributorDetail READ distributorDetail NOTIFY distributorChanged)
    Q_PROPERTY(bool isLoading READ isLoading NOTIFY isLoadingChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)

public:
    enum Step {
        Auth = 0,
        Device = 1,
    };
    Q_ENUM(Step)

    explicit SetupController(AppContainer *container, QObject *parent = nullptr);

    int step() const { return m_step; }
    QString serverUrl() const { return m_serverUrl; }
    void setServerUrl(const QString &value);

    QString pairingCode() const { return m_pairingCode; }
    void setPairingCode(const QString &value);

    QString deviceName() const { return m_deviceName; }
    void setDeviceName(const QString &value);

    bool distributorFound() const { return m_distributorFound; }
    QString distributorName() const { return m_distributorName; }
    QString distributorDetail() const { return m_distributorDetail; }

    bool isLoading() const { return m_isLoading; }
    QString errorMessage() const { return m_errorMessage; }

    Q_INVOKABLE void connectAndProceed();
    Q_INVOKABLE void backToAuth();
    Q_INVOKABLE void refreshDistributor();
    Q_INVOKABLE void registerDevice();

Q_SIGNALS:
    void stepChanged();
    void serverUrlChanged();
    void pairingCodeChanged();
    void deviceNameChanged();
    void distributorChanged();
    void isLoadingChanged();
    void errorMessageChanged();
    void setupCompleted();

private:
    void setLoading(bool loading);
    void setError(const QString &error);

    AppContainer *m_container = nullptr;
    int m_step = Auth;
    QString m_serverUrl;
    QString m_pairingCode;
    QString m_deviceName;
    bool m_distributorFound = false;
    QString m_distributorName;
    QString m_distributorDetail;
    bool m_isLoading = false;
    QString m_errorMessage;
};

} // namespace EventPush
