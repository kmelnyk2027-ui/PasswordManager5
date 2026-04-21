#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QMessageBox>
#include <QApplication>
#include <QStyle>
#include <QHeaderView>
#include <QSqlError>
#include <QDebug>
#include <QDir>
#include <QtConcurrent>
#include <QCryptographicHash>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QEventLoop>

static BatchCheckResult checkAllPasswordsBatch(const QList<PasswordEntry> &entries)
{
    BatchCheckResult result;
    result.total = entries.size();
    result.checked = 0;
    result.compromised = 0;
    for (const PasswordEntry &entry : entries) {
        if (entry.password.isEmpty()) {
            result.checked++;
            result.results.append({entry.id, false, 0});
            continue;
        }
        QByteArray sha1 = QCryptographicHash::hash(
                              entry.password.toUtf8(),
                              QCryptographicHash::Sha1
                              ).toHex().toUpper();
        QByteArray prefix = sha1.left(5);
        QByteArray suffix = sha1.mid(5);

        QUrl url("https://api.pwnedpasswords.com/range/" + prefix);
        QNetworkRequest request(url);
        request.setTransferTimeout(10000);
        request.setRawHeader("User-Agent", "PasswordManager/1.0");
        request.setRawHeader("Add-Padding", "true");

        QNetworkAccessManager nam;
        QNetworkReply *reply = nam.get(request);
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();

        bool found = false;
        int count = 0;
        if (reply->error() == QNetworkReply::NoError) {
            QByteArray data = reply->readAll();
            QList<QByteArray> lines = data.split('\n');
            for (const QByteArray &line : lines) {
                if (line.isEmpty()) continue;
                QList<QByteArray> parts = line.split(':');
                if (parts.size() >= 2 && parts[0] == suffix) {
                    found = true;
                    count = parts[1].toInt();
                    break;
                }
            }
        }
        reply->deleteLater();

        result.results.append({entry.id, found, count});
        if (found) result.compromised++;
        result.checked++;
    }
    return result;
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , batchWatcher(nullptr)
{
    ui->setupUi(this);

    if (!dbManager.open("passwords.db")) {
        QMessageBox::critical(this, tr("Database Error"),
                              tr("Failed to open database: %1").arg(dbManager.database().lastError().text()));
        return;
    }
    if (!dbManager.initializeSchema()) {
        QMessageBox::critical(this, tr("Database Error"),
                              tr("Failed to initialize database schema."));
        return;
    }

    repository = new PasswordRepository(dbManager.database());
    sourceModel = new PasswordTableModel(this);
    sourceModel->setRepository(repository);

    proxyModel = new PasswordFilterProxyModel(this);
    proxyModel->setSourceModel(sourceModel);

    ui->tableView->setModel(proxyModel);
    ui->tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->tableView->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->tableView->setEditTriggers(
        QAbstractItemView::DoubleClicked |
        QAbstractItemView::EditKeyPressed |
        QAbstractItemView::SelectedClicked
        );
    ui->tableView->horizontalHeader()->setFont(QFont("Segoe UI", 10, QFont::Bold));
    ui->tableView->horizontalHeader()->setSectionResizeMode(PasswordTableModel::TitleColumn, QHeaderView::Stretch);
    ui->tableView->horizontalHeader()->setSectionResizeMode(PasswordTableModel::IdColumn, QHeaderView::ResizeToContents);
    ui->tableView->horizontalHeader()->setSectionResizeMode(PasswordTableModel::UsernameColumn, QHeaderView::ResizeToContents);
    ui->tableView->horizontalHeader()->setSectionResizeMode(PasswordTableModel::PasswordColumn, QHeaderView::ResizeToContents);
    ui->tableView->horizontalHeader()->setSectionResizeMode(PasswordTableModel::WebsiteColumn, QHeaderView::ResizeToContents);
    ui->tableView->horizontalHeader()->setSectionResizeMode(PasswordTableModel::CategoryColumn, QHeaderView::ResizeToContents);
    ui->tableView->horizontalHeader()->setSectionResizeMode(PasswordTableModel::UpdatedAtColumn, QHeaderView::ResizeToContents);
    ui->tableView->horizontalHeader()->setSectionResizeMode(PasswordTableModel::LeakedColumn, QHeaderView::ResizeToContents);

    leakChecker = new PasswordLeakChecker(this);
    connect(leakChecker, &PasswordLeakChecker::checkCompleted, this, &MainWindow::onLeakCheckCompleted);
    connect(leakChecker, &PasswordLeakChecker::checkFailed, this, &MainWindow::onLeakCheckFailed);

    loadData();

    if (sourceModel->rowCount() == 0) {
        createSampleData();
        loadData();
    }

    ui->actionNew->setIcon(QApplication::style()->standardIcon(QStyle::SP_FileIcon));
    ui->actionEdit->setIcon(QApplication::style()->standardIcon(QStyle::SP_FileDialogDetailedView));
    ui->actionDelete->setIcon(QApplication::style()->standardIcon(QStyle::SP_TrashIcon));
    ui->actionSave->setIcon(QApplication::style()->standardIcon(QStyle::SP_DialogSaveButton));
    ui->actionExit->setIcon(QApplication::style()->standardIcon(QStyle::SP_DialogCloseButton));

    connect(ui->actionNew, &QAction::triggered, this, &MainWindow::onNew);
    connect(ui->actionEdit, &QAction::triggered, this, &MainWindow::onEdit);
    connect(ui->actionDelete, &QAction::triggered, this, &MainWindow::onDelete);
    connect(ui->actionSave, &QAction::triggered, this, &MainWindow::onSave);
    connect(ui->actionExit, &QAction::triggered, this, &MainWindow::onExit);
    connect(ui->searchEdit, &QLineEdit::textChanged, this, &MainWindow::onSearchTextChanged);
    connect(ui->categoryCombo, &QComboBox::currentTextChanged, this, &MainWindow::onCategoryFilterChanged);
    connect(ui->checkPasswordButton, &QPushButton::clicked, this, &MainWindow::onCheckPassword);
    connect(ui->checkAllButton, &QPushButton::clicked, this, &MainWindow::onCheckAllPasswords);

    updateEmptyState();
}

MainWindow::~MainWindow()
{
    if (batchWatcher) {
        batchWatcher->cancel();
        batchWatcher->waitForFinished();
        delete batchWatcher;
    }
    delete ui;
    delete repository;
}

void MainWindow::loadData()
{
    QList<PasswordEntry> entries = repository->loadAll();
    sourceModel->setEntries(entries);
    updateEmptyState();
}

void MainWindow::createSampleData()
{
    PasswordEntry e;
    e.title = "GitHub";
    e.username = "user@example.com";
    e.password = "gh_secret_123";
    e.website = "https://github.com";
    e.category = "Development";
    e.updatedAt = QDateTime::currentDateTime();
    e.leaked = false;
    e.leakCount = 0;
    repository->insert(e);

    e.title = "Google";
    e.username = "myaccount@gmail.com";
    e.password = "google_pass";
    e.website = "https://google.com";
    e.category = "Email";
    e.updatedAt = QDateTime::currentDateTime();
    e.leaked = false;
    e.leakCount = 0;
    repository->insert(e);

    e.title = "Facebook";
    e.username = "user@facebook.com";
    e.password = "fb_password";
    e.website = "https://facebook.com";
    e.category = "Social";
    e.updatedAt = QDateTime::currentDateTime();
    e.leaked = false;
    e.leakCount = 0;
    repository->insert(e);

    e.title = "AWS Console";
    e.username = "admin@company.com";
    e.password = "aws_secret";
    e.website = "https://aws.amazon.com";
    e.category = "Development";
    e.updatedAt = QDateTime::currentDateTime();
    e.leaked = false;
    e.leakCount = 0;
    repository->insert(e);

    e.title = "Outlook";
    e.username = "work@company.com";
    e.password = "outlook_pass";
    e.website = "https://outlook.com";
    e.category = "Email";
    e.updatedAt = QDateTime::currentDateTime();
    e.leaked = false;
    e.leakCount = 0;
    repository->insert(e);
}

void MainWindow::updateEmptyState()
{
    bool empty = (proxyModel->rowCount() == 0);
    ui->emptyLabel->setVisible(empty);
    ui->tableView->setVisible(!empty);
}

void MainWindow::onSearchTextChanged(const QString &text)
{
    proxyModel->setSearchText(text);
    updateEmptyState();
}

void MainWindow::onCategoryFilterChanged(const QString &category)
{
    proxyModel->setCategoryFilter(category);
    updateEmptyState();
}

PasswordEntry MainWindow::currentSelectedEntry() const
{
    QModelIndex current = ui->tableView->currentIndex();
    if (!current.isValid()) return PasswordEntry();
    QModelIndex sourceIdx = proxyModel->mapToSource(current);
    int row = sourceIdx.row();
    return sourceModel->entryAt(row);
}

void MainWindow::updateLeakedStatusInModel(int row, bool leaked, int leakCount)
{
    sourceModel->updateLeaked(row, leaked, leakCount);
}

void MainWindow::onCheckPassword()
{
    PasswordEntry entry = currentSelectedEntry();
    if (entry.password.isEmpty()) {
        QMessageBox::information(this, tr("Check Password"), tr("No password selected or password is empty."));
        return;
    }
    ui->checkPasswordButton->setEnabled(false);
    ui->checkResultLabel->setText(tr("Checking..."));
    leakChecker->checkPassword(entry.password);
}

void MainWindow::onLeakCheckCompleted(bool found, int count)
{
    ui->checkPasswordButton->setEnabled(true);
    PasswordEntry entry = currentSelectedEntry();
    int row = -1;
    for (int i = 0; i < sourceModel->rowCount(); ++i) {
        if (sourceModel->entryAt(i).id == entry.id) {
            row = i;
            break;
        }
    }
    if (row >= 0) {
        updateLeakedStatusInModel(row, found, count);
    }
    if (found) {
        ui->checkResultLabel->setText(tr("PASSWORD COMPROMISED! Found in %1 data breaches.").arg(count));
        ui->checkResultLabel->setStyleSheet("color: red; font-weight: bold;");
    } else {
        ui->checkResultLabel->setText(tr("Password not found in known breaches."));
        ui->checkResultLabel->setStyleSheet("color: green;");
    }
}

void MainWindow::onLeakCheckFailed(const QString &errorMessage)
{
    ui->checkPasswordButton->setEnabled(true);
    ui->checkResultLabel->setText(tr("Check failed: %1").arg(errorMessage));
    ui->checkResultLabel->setStyleSheet("color: orange;");
}

void MainWindow::onCheckAllPasswords()
{
    if (batchWatcher) {
        QMessageBox::information(this, tr("Batch Check"), tr("Check already in progress."));
        return;
    }

    QList<PasswordEntry> entries = sourceModel->entries();
    if (entries.isEmpty()) {
        QMessageBox::information(this, tr("Batch Check"), tr("No passwords to check."));
        return;
    }

    ui->checkAllButton->setEnabled(false);
    ui->progressBar->setVisible(true);
    ui->progressBar->setRange(0, entries.size());
    ui->progressBar->setValue(0);
    ui->batchStatusLabel->setVisible(true);
    ui->batchStatusLabel->setText(tr("Checking passwords... 0 / %1").arg(entries.size()));

    QFuture<BatchCheckResult> future = QtConcurrent::run(checkAllPasswordsBatch, entries);
    batchWatcher = new QFutureWatcher<BatchCheckResult>(this);
    connect(batchWatcher, &QFutureWatcher<BatchCheckResult>::finished, this, &MainWindow::onBatchFinished);
    batchWatcher->setFuture(future);
}

void MainWindow::onBatchFinished()
{
    if (!batchWatcher) return;
    BatchCheckResult result = batchWatcher->result();
    for (const auto &res : result.results) {
        for (int i = 0; i < sourceModel->rowCount(); ++i) {
            if (sourceModel->entryAt(i).id == res.id) {
                updateLeakedStatusInModel(i, res.found, res.count);
                break;
            }
        }
    }
    ui->checkAllButton->setEnabled(true);
    ui->progressBar->setVisible(false);
    ui->batchStatusLabel->setText(tr("Batch check completed. Compromised: %1 / %2").arg(result.compromised).arg(result.total));
    batchWatcher->deleteLater();
    batchWatcher = nullptr;
}

void MainWindow::onNew()
{
    PasswordEntry empty;
    empty.title = "";
    empty.username = "";
    empty.password = "";
    empty.website = "";
    empty.category = "";
    empty.updatedAt = QDateTime::currentDateTime();
    empty.leaked = false;
    empty.leakCount = 0;
    if (!repository->insert(empty)) {
        QMessageBox::warning(this, tr("Error"), tr("Could not create new record."));
        return;
    }
    loadData();
    int newRow = sourceModel->rowCount() - 1;
    QModelIndex sourceIdx = sourceModel->index(newRow, PasswordTableModel::TitleColumn);
    QModelIndex proxyIdx = proxyModel->mapFromSource(sourceIdx);
    ui->tableView->scrollTo(proxyIdx);
    ui->tableView->setCurrentIndex(proxyIdx);
    ui->tableView->edit(proxyIdx);
}

void MainWindow::onEdit()
{
    QModelIndex current = ui->tableView->currentIndex();
    if (!current.isValid()) return;
    ui->tableView->edit(current);
}

void MainWindow::onDelete()
{
    QModelIndex current = ui->tableView->currentIndex();
    if (!current.isValid()) return;
    QModelIndex sourceIdx = proxyModel->mapToSource(current);
    int row = sourceIdx.row();
    PasswordEntry e = sourceModel->entryAt(row);
    QMessageBox::StandardButton reply = QMessageBox::question(
        this, tr("Delete Record"),
        tr("Are you sure you want to delete the selected record?"),
        QMessageBox::Yes | QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        if (!repository->remove(e.id)) {
            QMessageBox::warning(this, tr("Error"), tr("Could not delete record."));
            return;
        }
        loadData();
    }
}

void MainWindow::onSave()
{
}

void MainWindow::onExit()
{
    close();
}
