#pragma once

#include <QCoreApplication>
#include <QString>

#include "appcontroller.h"

// ─────────────────────────────────────────────────────────────────────────────
//  StatusDisplay — how AppController's status shows: the toolbar's status dot
//  (its colour) and the text in its tooltip and the tray's.
//
//  An error, while AppController holds one, shows instead, as it came.  The
//  text is in the current UI language, so ask again after a language change.
//  No widgets, so it is tested headless.
// ─────────────────────────────────────────────────────────────────────────────
struct StatusDisplay
{
    Q_DECLARE_TR_FUNCTIONS(StatusDisplay)

public:
    const char* color;   // a Theme colour (theme.h)
    QString     text;

    // `error` is AppController::error(): empty when there is none.
    static StatusDisplay of(AppController::Status status, const QString& error = QString());
};
