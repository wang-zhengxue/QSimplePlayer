#pragma once

#include <QAbstractListModel>
#include <QVector>

#include "playlistitem.h"

// 既作为 QML 列表模型，又负责维护当前播放项索引。
class PlaylistModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)

public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        SourceRole,
        UrlRole,
        DurationMsRole
    };
    Q_ENUM(Roles)

    explicit PlaylistModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const;
    int currentIndex() const;

    void setCurrentIndex(int index);
    int indexOfUrl(const QUrl &url) const;
    int appendItem(const PlaylistItem &item);
    int appendUrl(const QUrl &url, qint64 durationMs = 0);
    PlaylistItem itemAt(int index) const;

    Q_INVOKABLE QVariantMap get(int index) const;
    Q_INVOKABLE bool removeAt(int index);
    Q_INVOKABLE void clear();

signals:
    void countChanged();
    void currentIndexChanged();

private:
    QVector<PlaylistItem> m_items;
    int m_currentIndex = -1;
};
