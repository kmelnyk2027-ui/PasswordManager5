#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include "passwordmodel.h"
#include "databasemanager.h"
#include "passwordrepository.h"
#include "passwordfilterproxymodel.h"
#include "passwordleakchecker.h"
#include <QFutureWatcher>

struct BatchCheckResult
{
    int total;
    int checked;
    int compromised;
    struct ItemResult { int id; bool found; int count; };
    QList<ItemResult> results;
};

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onNew();
    void onEdit();
    void onDelete();
    void onSave();
    void onExit();
    void onSearchTextChanged(const QString &text);
    void onCategoryFilterChanged(const QString &category);
    void onCheckPassword();
    void onCheckAllPasswords();
    void onLeakCheckCompleted(bool found, int count);
    void onLeakCheckFailed(const QString &errorMessage);
    void onBatchFinished();

private:
    Ui::MainWindow *ui;
    PasswordTableModel *sourceModel;
    PasswordFilterProxyModel *proxyModel;
    PasswordRepository *repository;
    DatabaseManager dbManager;
    PasswordLeakChecker *leakChecker;
    QFutureWatcher<BatchCheckResult> *batchWatcher;

    void loadData();
    void createSampleData();
    void updateEmptyState();
    PasswordEntry currentSelectedEntry() const;
    void updateLeakedStatusInModel(int row, bool leaked, int leakCount);
};

#endif
