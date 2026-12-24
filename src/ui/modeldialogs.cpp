#include "modeldialogs.h"

#include "appcontroller.h"
#include "theme.h"

#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QWidget>

ModelDialogs::ModelDialogs(AppController* app, QWidget* window)
    : QObject(window)
    , m_app(app)
    , m_window(window)
{
    connect(m_app, &AppController::modelDownloadStarted,  this, &ModelDialogs::showDownload);
    connect(m_app, &AppController::modelDownloadProgress, this, &ModelDialogs::showProgress);
    connect(m_app, &AppController::modelLoading,          this, &ModelDialogs::closeDownload);
    connect(m_app, &AppController::modelFailed,           this, &ModelDialogs::showFailure);
}

QProgressDialog* ModelDialogs::downloadDialog() const { return m_download; }
QMessageBox*     ModelDialogs::failureMessage() const { return m_failure; }

// The cancelable download progress dialog.  Reused (and reset) when a
// download replaces another.
void ModelDialogs::showDownload()
{
    if (!m_download) {
        m_download = new QProgressDialog(
            tr("Downloading speech recognition model…"), tr("Cancel"),
            0, 100, m_window);
        m_download->setWindowTitle(tr("TrackType"));
        m_download->setWindowModality(Qt::WindowModal);
        m_download->setMinimumDuration(0);
        m_download->setAutoClose(false);
        m_download->setAutoReset(false);
        m_download->setStyleSheet(Theme::sheet("dialog-buttons"));
        connect(m_download, &QProgressDialog::canceled,
                m_app, &AppController::cancelModelDownload);
    }
    m_download->setMaximum(100);
    m_download->setValue(0);
}

void ModelDialogs::showProgress(qint64 received, qint64 total)
{
    if (!m_download)
        return;
    if (total > 0) {
        m_download->setMaximum(100);
        m_download->setValue(int((received * 100) / total));
    } else {
        m_download->setMaximum(0);   // unknown length → busy indicator
    }
}

void ModelDialogs::closeDownload()
{
    if (!m_download)
        return;
    // QProgressDialog emits canceled() when closed; that is not the user's.
    m_download->disconnect(m_app);
    m_download->close();
    m_download->deleteLater();
    m_download = nullptr;
}

// Not exec(): the answer may start a download, whose dialog should not open
// inside this box's event loop.
void ModelDialogs::showFailure(const QString& error)
{
    closeDownload();
    const bool canDownload = m_app->canDownloadModel();
    const QString text = canDownload
        ? tr("The speech recognition model is not available:\n%1\n\n"
             "Dictation will be unavailable until it is downloaded again.")
        : tr("The speech recognition model is not available:\n%1\n\n"
             "Dictation will be unavailable until you choose another one in Settings.");
    m_failure = new QMessageBox(QMessageBox::Warning, tr("TrackType"), text.arg(error),
        QMessageBox::NoButton, m_window->isVisible() ? m_window : nullptr);
    m_failure->setAttribute(Qt::WA_DeleteOnClose);
    m_failure->addButton(QMessageBox::Close)->setText(tr("Close"));
    if (canDownload) {
        QPushButton* again = m_failure->addButton(tr("Download Again"),
                                                  QMessageBox::AcceptRole);
        m_failure->setDefaultButton(again);
        connect(m_failure, &QMessageBox::buttonClicked, this, [this, again](QAbstractButton* b){
            if (b == again)
                m_app->downloadModelAgain();
        });
    }
    m_failure->open();
}
