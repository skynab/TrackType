#pragma once

#include <QObject>
#include <QPointer>

QT_BEGIN_NAMESPACE
class QMessageBox;
class QProgressDialog;
class QWidget;
QT_END_NAMESPACE

class AppController;

// ─────────────────────────────────────────────────────────────────────────────
//  ModelDialogs — what the user sees of the speech model's way in, as
//  AppController reports it:
//
//    * a download: a progress dialog the user can cancel, closed once the
//      model is loading (or the download failed);
//    * a model that is not usable (a failed download, a damaged file, one the
//      recognizer could not load): a message saying why, with Download Again
//      unless it is the user's own file, which TrackType cannot download.
//
//  Both are over `window` while it shows, on their own otherwise (the app may
//  start in the tray).  `app` and `window` are borrowed; the dialogs live as
//  long as `window`, which owns this.
// ─────────────────────────────────────────────────────────────────────────────
class ModelDialogs : public QObject
{
    Q_OBJECT
public:
    ModelDialogs(AppController* app, QWidget* window);

    // What shows now, if anything (for tests).
    QProgressDialog* downloadDialog() const;
    QMessageBox*     failureMessage() const;

private:
    void showDownload();
    void showProgress(qint64 received, qint64 total);
    void closeDownload();
    void showFailure(const QString& error);

    AppController*            m_app;
    QWidget*                  m_window;
    QPointer<QProgressDialog> m_download;
    QPointer<QMessageBox>     m_failure;
};
