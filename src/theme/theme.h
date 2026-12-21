#pragma once

#include <QString>

// TrackType's colours, in one place.
//
// Widgets are styled with Qt style sheets, one file per surface in styles/
// (embedded as :/styles/<name>.qss).  Write a colour in a sheet as its token,
// "@" plus the name in the table below (e.g. "border: 1px solid @accent"), and
// load the sheet with Theme::sheet(), which puts in the colours.  Painting
// code can use the constants directly: QColor(Theme::Accent).
//
// No GUI dependency, so it is testable headless.
namespace Theme {

//                                              token
inline constexpr char Background[]      = "#2D2D2D";  // @background       window / dialog body
inline constexpr char Surface[]         = "#1A1A1A";  // @surface          title bar, inputs, popups, text on orange
inline constexpr char Accent[]          = "#FFA600";  // @accent           brand orange
inline constexpr char AccentHover[]     = "#FFB833";  // @accent-hover
inline constexpr char AccentPressed[]   = "#CC8400";  // @accent-pressed
inline constexpr char AccentDim[]       = "#4D3300";  // @accent-dim       Dictate button while on
inline constexpr char Button[]          = "#3A3A3A";  // @button           toolbar buttons
inline constexpr char ButtonHover[]     = "#4A4A4A";  // @button-hover
inline constexpr char ButtonPressed[]   = "#2A2A2A";  // @button-pressed
inline constexpr char FlatButton[]      = "#3D3D3D";  // @flat-button      secondary dialog buttons
inline constexpr char FlatButtonHover[] = "#4D4D4D";  // @flat-button-hover
inline constexpr char Border[]          = "#555555";  // @border
inline constexpr char Divider[]         = "#444444";  // @divider
inline constexpr char Text[]            = "#FFFFFF";  // @text
inline constexpr char TextMuted[]       = "#979797";  // @text-muted       dialog labels
inline constexpr char TextFaint[]       = "#666666";  // @text-faint       version line
inline constexpr char Glyph[]           = "#CCCCCC";  // @glyph            toolbar button glyphs
inline constexpr char Danger[]          = "#CC3333";  // @danger           close button, errors
inline constexpr char DangerPressed[]   = "#991111";  // @danger-pressed
inline constexpr char Overlay[]         = "rgba(0,0,0,0.5)";  // @overlay  meter trough

// Status dot in the toolbar (StatusDisplay picks one for each status).
inline constexpr char StatusIdle[]         = "#888888";  // @status-idle
inline constexpr char StatusListening[]    = "#3FB950";  // @status-listening
inline constexpr char StatusTranscribing[] = "#3B82F6";  // @status-transcribing
inline constexpr char StatusPaused[]       = "#E3B341";  // @status-paused

// `sheet` with each @token replaced by its colour.  An unknown token is left
// as it is (and logged), so a typo shows up as a style-sheet parse warning.
QString css(const char* sheet);
QString css(const QString& sheet);

// The style sheet :/styles/<name>.qss, its colours filled in (css()).  Empty,
// and logged, if there is no such sheet.
QString sheet(const char* name);

} // namespace Theme
