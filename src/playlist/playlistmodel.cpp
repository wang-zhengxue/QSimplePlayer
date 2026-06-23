#include "playlistmodel.h"

#include <QFileInfo>

PlaylistModel::PlaylistModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int PlaylistModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }

    return m_items.size();
}

QVariant PlaylistModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }

    const PlaylistItem &item = m_items.at(index.row());
    switch (role) {
    case TitleRole:
        return item.title;
    case SourceRole:
        return item.source;
    case UrlRole:
        return item.url;
    case DurationMsRole:
        return item.durationMs;
    default:
        return {};
    }
}

QHash<int, QByteArray> PlaylistModel::roleNames() const
{
    return {
        {TitleRole, "title"},
        {SourceRole, "source"},
        {UrlRole, "url"},
        {DurationMsRole, "durationMs"},
    };
}

int PlaylistModel::count() const
{
    return m_items.size();
}

int PlaylistModel::currentIndex() const
{
    return m_currentIndex;
}

void PlaylistModel::setCurrentIndex(int index)
{
    if (index < -1 || index >= m_items.size() || m_currentIndex == index) {
        return;
    }

    m_currentIndex = index;
    emit currentIndexChanged();
}

int PlaylistModel::indexOfUrl(const QUrl &url) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).url == url) {
            return i;
        }
    }

    return -1;
}

int PlaylistModel::appendItem(const PlaylistItem &item)
{
    const int existingIndex = indexOfUrl(item.url);
    if (existingIndex >= 0) {
        // 同一路径只保留一份，避免 UI 列表和“当前项”逻辑出现重复项歧义。
        return existingIndex;
    }

    const int insertIndex = m_items.size();
    beginInsertRows(QModelIndex(), insertIndex, insertIndex);
    m_items.push_back(item);
    endInsertRows();
    emit countChanged();
    return insertIndex;
}

int PlaylistModel::appendUrl(const QUrl &url, qint64 durationMs)
{
    const QString displaySource = url.isLocalFile() ? url.toLocalFile() : url.toString();
    const QFileInfo fileInfo(url.toLocalFile());
    PlaylistItem item;
    item.title = fileInfo.fileName().isEmpty() ? displaySource : fileInfo.fileName();
    item.source = displaySource;
    item.url = url;
    item.durationMs = durationMs;
    return appendItem(item);
}

PlaylistItem PlaylistModel::itemAt(int index) const
{
    if (index < 0 || index >= m_items.size()) {
        return {};
    }

    return m_items.at(index);
}

QVariantMap PlaylistModel::get(int index) const
{
    if (index < 0 || index >= m_items.size()) {
        return {};
    }

    const PlaylistItem &item = m_items.at(index);
    return {
        {"title", item.title},
        {"source", item.source},
        {"url", item.url},
        {"durationMs", item.durationMs},
    };
}

bool PlaylistModel::removeAt(int index)
{
    if (index < 0 || index >= m_items.size()) {
        return false;
    }

    beginRemoveRows(QModelIndex(), index, index);
    m_items.removeAt(index);
    endRemoveRows();
    emit countChanged();

    if (m_items.isEmpty()) {
        setCurrentIndex(-1);
    } else if (m_currentIndex == index) {
        // 删除当前项后，尽量把选择落在原位置；如果删的是最后一项，就退到新的末尾。
        setCurrentIndex(qMin(index, m_items.size() - 1));
    } else if (m_currentIndex > index) {
        // 删除当前项之前的元素会导致后续索引左移，currentIndex 需要同步回退。
        setCurrentIndex(m_currentIndex - 1);
    }

    return true;
}

void PlaylistModel::clear()
{
    if (m_items.isEmpty()) {
        return;
    }

    // reset model 比逐项 remove 更适合“整表清空”，QML 侧也能更稳定地接收一次性刷新。
    beginResetModel();
    m_items.clear();
    m_currentIndex = -1;
    endResetModel();
    emit countChanged();
    emit currentIndexChanged();
}
