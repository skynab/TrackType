#include "transcriptpreview.h"

#include <QLabel>
#include <QVBoxLayout>

#include "theme.h"

TranscriptPreview::TranscriptPreview(QWidget* parent)
    : QWidget(parent,
              Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint
              | Qt::WindowDoesNotAcceptFocus)
{
    // Never activate/steal focus from the app being dictated into, and stay
    // visible while another app is frontmost (the dictation target has focus).
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_MacAlwaysShowToolWindow);
    setFocusPolicy(Qt::NoFocus);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 5, 8, 5);

    m_label = new QLabel;
    m_label->setWordWrap(true);
    m_label->setTextInteractionFlags(Qt::NoTextInteraction);
    layout->addWidget(m_label);

    // The app's dark/orange palette (matches the toolbar tooltip style).
    setStyleSheet(Theme::sheet("preview"));
    setMaximumWidth(360);
}

void TranscriptPreview::showText(const QString& text, const QRect& anchorGlobal)
{
    if (text.isEmpty()) {
        hide();
        return;
    }
    m_label->setText(text);
    // The direction of what was said, not of the UI, or the full stop of an
    // English sentence would show at its start in an Arabic UI.
    m_label->setLayoutDirection(text.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight);
    adjustSize();

    // Just below the toolbar, at least as wide, and lined up with the side the
    // UI starts from: the left, or the right in a right-to-left UI.
    const int w = qMax(width(), anchorGlobal.width());
    setFixedWidth(qMin(w, maximumWidth()));
    adjustSize();
    const int x = isRightToLeft() ? anchorGlobal.right() + 1 - width() : anchorGlobal.left();
    move(x, anchorGlobal.bottom() + 4);

    if (!isVisible())
        show();
}
