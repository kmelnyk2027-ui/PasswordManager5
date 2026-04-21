#include "passwordrepository.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>

PasswordRepository::PasswordRepository(const QSqlDatabase &db)
    : m_db(db)
{
}

QList<PasswordEntry> PasswordRepository::loadAll() const
{
    QList<PasswordEntry> entries;
    QSqlQuery query(m_db);
    if (!query.exec("SELECT id, title, username, password, website, category, updated_at, leaked, leak_count FROM passwords")) {
        return entries;
    }

    while (query.next()) {
        PasswordEntry e;
        e.id = query.value(0).toInt();
        e.title = query.value(1).toString();
        e.username = query.value(2).toString();
        e.password = query.value(3).toString();
        e.website = query.value(4).toString();
        e.category = query.value(5).toString();
        e.updatedAt = QDateTime::fromString(query.value(6).toString(), Qt::ISODate);
        e.leaked = query.value(7).toBool();
        e.leakCount = query.value(8).toInt();
        entries.append(e);
    }
    return entries;
}

bool PasswordRepository::insert(const PasswordEntry &entry)
{
    QSqlQuery query(m_db);
    query.prepare(
        "INSERT INTO passwords (title, username, password, website, category, updated_at, leaked, leak_count) "
        "VALUES (:title, :username, :password, :website, :category, :updatedAt, :leaked, :leakCount)"
        );
    query.bindValue(":title", entry.title);
    query.bindValue(":username", entry.username);
    query.bindValue(":password", entry.password);
    query.bindValue(":website", entry.website);
    query.bindValue(":category", entry.category);
    query.bindValue(":updatedAt", entry.updatedAt.toString(Qt::ISODate));
    query.bindValue(":leaked", entry.leaked ? 1 : 0);
    query.bindValue(":leakCount", entry.leakCount);
    return query.exec();
}

bool PasswordRepository::update(const PasswordEntry &entry)
{
    QSqlQuery query(m_db);
    query.prepare(
        "UPDATE passwords SET "
        "title = :title, "
        "username = :username, "
        "password = :password, "
        "website = :website, "
        "category = :category, "
        "updated_at = :updatedAt, "
        "leaked = :leaked, "
        "leak_count = :leakCount "
        "WHERE id = :id"
        );
    query.bindValue(":title", entry.title);
    query.bindValue(":username", entry.username);
    query.bindValue(":password", entry.password);
    query.bindValue(":website", entry.website);
    query.bindValue(":category", entry.category);
    query.bindValue(":updatedAt", entry.updatedAt.toString(Qt::ISODate));
    query.bindValue(":leaked", entry.leaked ? 1 : 0);
    query.bindValue(":leakCount", entry.leakCount);
    query.bindValue(":id", entry.id);
    return query.exec();
}

bool PasswordRepository::remove(int id)
{
    QSqlQuery query(m_db);
    query.prepare("DELETE FROM passwords WHERE id = :id");
    query.bindValue(":id", id);
    return query.exec();
}

bool PasswordRepository::updateLeaked(int id, bool leaked, int leakCount)
{
    QSqlQuery query(m_db);
    query.prepare("UPDATE passwords SET leaked = :leaked, leak_count = :leakCount WHERE id = :id");
    query.bindValue(":leaked", leaked ? 1 : 0);
    query.bindValue(":leakCount", leakCount);
    query.bindValue(":id", id);
    return query.exec();
}
