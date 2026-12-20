// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>

class ProjectController;

/// Draws one sheet of the current solution. Hovering a part highlights it
/// (and the matching table row) through ProjectController::highlightedPart.
class SheetView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(ProjectController *controller READ controller WRITE setController NOTIFY controllerChanged)
    Q_PROPERTY(int sheetIndex READ sheetIndex WRITE setSheetIndex NOTIFY sheetIndexChanged)
    Q_PROPERTY(QColor textColor MEMBER m_textColor NOTIFY styleChanged)
    Q_PROPERTY(QColor highlightColor MEMBER m_highlightColor NOTIFY styleChanged)
    Q_PROPERTY(QColor backgroundColor MEMBER m_backgroundColor NOTIFY styleChanged)
    Q_PROPERTY(qreal fontPixelSize MEMBER m_fontPixelSize NOTIFY styleChanged)
    Q_PROPERTY(bool showLabels MEMBER m_showLabels NOTIFY styleChanged)
    Q_PROPERTY(bool showCutOrder MEMBER m_showCutOrder NOTIFY styleChanged)
    /// Workshop mode: index of the cut to highlight on this sheet, -1 = none.
    Q_PROPERTY(int currentCut MEMBER m_currentCut NOTIFY styleChanged)
    /// Disables hover highlighting (workshop mode).
    Q_PROPERTY(bool interactive MEMBER m_interactive NOTIFY styleChanged)
    /// Description of the part under the mouse, for a tooltip.
    Q_PROPERTY(QString hoverText READ hoverText NOTIFY hoverTextChanged)
    /// Mouse position of the last hover, for placing the tooltip.
    Q_PROPERTY(QPointF hoverPosition READ hoverPosition NOTIFY hoverTextChanged)
    /// Ignores hovering while the plan scrolls, so that parts passing under
    /// the mouse are not highlighted (each highlight repaints).
    Q_PROPERTY(bool hoverSuspended READ hoverSuspended WRITE setHoverSuspended NOTIFY hoverSuspendedChanged)

public:
    explicit SheetView(QQuickItem *parent = nullptr);

    void paint(QPainter *painter) override;

    ProjectController *controller() const
    {
        return m_controller;
    }
    void setController(ProjectController *controller);
    int sheetIndex() const
    {
        return m_sheetIndex;
    }
    void setSheetIndex(int index);
    QString hoverText() const
    {
        return m_hoverText;
    }
    QPointF hoverPosition() const
    {
        return m_hoverPosition;
    }
    bool hoverSuspended() const
    {
        return m_hoverSuspended;
    }
    void setHoverSuspended(bool suspended);

Q_SIGNALS:
    void controllerChanged();
    void sheetIndexChanged();
    void styleChanged();
    void hoverTextChanged();
    void hoverSuspendedChanged();

protected:
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;

private:
    int m_currentCut = -1;
    bool m_interactive = true;
    void setHoverText(const QString &text);
    void clearHover();
    bool containsPart(int partIndex) const;

    QPointer<ProjectController> m_controller;
    int m_sheetIndex = -1;
    QColor m_textColor = Qt::black;
    QColor m_highlightColor = QColor(0x3d, 0xae, 0xe9);
    QColor m_backgroundColor = Qt::white;
    qreal m_fontPixelSize = 11;
    bool m_showLabels = true;
    bool m_showCutOrder = false;
    QString m_hoverText;
    QPointF m_hoverPosition;
    int m_hoveredPart = -1;
    bool m_hoverSuspended = false;
    /// Highlighted part drawn by the last paint, -1 = none on this sheet.
    int m_paintedHighlight = -1;
};

/// Draws one bar of the linear cutting plan.
class BarView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(ProjectController *controller READ controller WRITE setController NOTIFY controllerChanged)
    Q_PROPERTY(int barIndex MEMBER m_barIndex NOTIFY styleChanged)
    Q_PROPERTY(QColor textColor MEMBER m_textColor NOTIFY styleChanged)
    Q_PROPERTY(QColor highlightColor MEMBER m_highlightColor NOTIFY styleChanged)
    Q_PROPERTY(qreal fontPixelSize MEMBER m_fontPixelSize NOTIFY styleChanged)
    /// Workshop mode: index of the piece to highlight, -1 = none.
    Q_PROPERTY(int currentPiece MEMBER m_currentPiece NOTIFY styleChanged)

public:
    explicit BarView(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;
    ProjectController *controller() const
    {
        return m_controller;
    }
    void setController(ProjectController *controller);

Q_SIGNALS:
    void controllerChanged();
    void styleChanged();

private:
    QPointer<ProjectController> m_controller;
    int m_barIndex = -1;
    int m_currentPiece = -1;
    QColor m_textColor = Qt::black;
    QColor m_highlightColor = QColor(0x3d, 0xae, 0xe9);
    qreal m_fontPixelSize = 11;
};
