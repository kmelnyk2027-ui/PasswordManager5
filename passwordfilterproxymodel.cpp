#include "passwordfilterproxymodel.h"
#include "passwordmodel.h"

PasswordFilterProxyModel::PasswordFilterProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
}

void PasswordFilterProxyModel::setSearchText(const QString &text)
{
    m_searchText = text;
    beginFilterChange();
    endFilterChange();
}

void PasswordFilterProxyModel::setCategoryFilter(const QString &category)
{
    m_categoryFilter = category;
    beginFilterChange();
    endFilterChange();
}

bool PasswordFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    QModelIndex titleIndex = sourceModel()->index(sourceRow, PasswordTableModel::TitleColumn, sourceParent);
    QModelIndex categoryIndex = sourceModel()->index(sourceRow, PasswordTableModel::CategoryColumn, sourceParent);

    QString title = sourceModel()->data(titleIndex).toString();
    QString category = sourceModel()->data(categoryIndex).toString();

    bool titleOk = m_searchText.isEmpty() || title.contains(m_searchText, Qt::CaseInsensitive);
    bool categoryOk = m_categoryFilter.isEmpty() || category == m_categoryFilter;

    return titleOk && categoryOk;
}
