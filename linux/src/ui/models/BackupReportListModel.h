// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVariantList>

namespace EventPush {

class MessageRepository;

struct BackupReportItem {
    QString id;
    bool isRead = false;
    bool hasParsedPayload = false;
    QString status;
    QString statusLabel;
    QString host;
    QString durationText;
    QString topMessage;
    QVariantList tasks;
    QString timeRangeText;
    QString source;
    QString createdAtText;
    QString fallbackTitle;
    QString fallbackBody;
    QString copyText;
};

class BackupReportListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool hasUnread READ hasUnread NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int issueCount READ issueCount NOTIFY countsChanged)
public:
    enum Filter {
        All = 0,
        Success = 1,
        Issues = 2,
    };
    Q_ENUM(Filter)

    enum Roles {
        IdRole = Qt::UserRole + 1,
        IsReadRole,
        HasParsedPayloadRole,
        StatusRole,
        StatusLabelRole,
        HostRole,
        DurationTextRole,
        TopMessageRole,
        TasksRole,
        TimeRangeTextRole,
        SourceRole,
        CreatedAtTextRole,
        FallbackTitleRole,
        FallbackBodyRole,
        CopyTextRole,
    };

    explicit BackupReportListModel(MessageRepository *repository, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int filter() const { return m_filter; }
    void setFilter(int filter);

    int totalCount() const { return m_allItems.size(); }
    int issueCount() const { return m_issueCount; }

    bool hasUnread() const;
    Q_INVOKABLE int indexOfId(const QString &id) const;
    void reload();

Q_SIGNALS:
    void filterChanged();
    void countChanged();
    void countsChanged();

private:
    void applyFilter();

    MessageRepository *m_repository = nullptr;
    QList<BackupReportItem> m_allItems;
    QList<BackupReportItem> m_filteredItems;
    int m_filter = All;
    int m_issueCount = 0;
};

} // namespace EventPush
