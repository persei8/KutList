// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "project.h"

#include <QAbstractTableModel>
#include <QQmlEngine>

class ProjectController;

/// Base class of the editable tables (parts, sheets, edge bands, materials).
///
/// The models do not own data: they read from the controller's project and
/// write every change through ProjectController::modify(), so that all edits
/// are undoable.
class ProjectTableModel : public QAbstractTableModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by ProjectController")

    Q_PROPERTY(bool canSwapDimensions READ canSwapDimensions CONSTANT)
    Q_PROPERTY(QString itemName READ itemName CONSTANT)

public:
    /// How a column is displayed and edited in QML.
    enum class Kind {
        Text,
        Length,
        Integer,
        Number,
        Bool,
        Material,
        EdgeBand,
        Grain,
        Edges, ///< icon summarizing the four edge bands, edited in a dialog
        Color,
        ReadOnly,
    };
    Q_ENUM(Kind)

    enum Roles {
        KindRole = Qt::UserRole + 1,
        ProblemRole, ///< translated problem text of the row, empty if valid
        OptionsRole, ///< list of choices for combo box columns
        PartIndexRole, ///< part index for highlighting, -1 for other tables
        ColumnWidthRole, ///< preferred column width in "M" characters
        WarningRole, ///< translated warning of the row (row is valid but needs attention), or empty
    };

    explicit ProjectTableModel(ProjectController *controller);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    /// Kind of a column as a lower-case string, e.g. "length" or "material".
    Q_INVOKABLE QString columnKind(int column) const;
    static QString kindName(Kind kind);
    Q_INVOKABLE int preferredColumnWidth(int column) const;
    /// Columns that exist for copy/paste and bulk edit but are not shown.
    Q_INVOKABLE virtual bool columnHidden(int column) const
    {
        Q_UNUSED(column)
        return false;
    }
    Q_INVOKABLE QString columnTitle(int column) const;
    Q_INVOKABLE QStringList columnOptions(int column) const;
    /// Columns that can be set for several rows at once.
    Q_INVOKABLE QList<int> bulkEditableColumns() const;

    Q_INVOKABLE void addRow();
    Q_INVOKABLE void removeRowList(const QList<int> &rows);
    Q_INVOKABLE void duplicateRows(const QList<int> &rows);
    Q_INVOKABLE void swapDimensions(const QList<int> &rows);
    /// Sets one column of several rows to the same value (bulk edit).
    Q_INVOKABLE void setColumnValue(const QList<int> &rows, int column, const QVariant &value);

    /// Copies the bounding rectangle of the given cells as tab separated text.
    Q_INVOKABLE void copyCells(const QList<int> &rows, const QList<int> &columns) const;
    /// Pastes tab separated text from the clipboard at the given cell,
    /// appending rows as needed. Returns the number of changed rows.
    Q_INVOKABLE int paste(int row, int column);
    int pasteText(int row, int column, const QString &text);

    virtual bool canSwapDimensions() const
    {
        return false;
    }
    virtual QString itemName() const = 0;

    /// Called by the controller after the project was replaced.
    void projectReplaced(const KutList::Project &before, const KutList::Project &after);

protected:
    virtual int count(const KutList::Project &p) const = 0;
    virtual Kind kind(int column) const = 0;
    virtual QString header(int column) const = 0;
    virtual int widthHint(int column) const;
    /// Display value of a cell (string, bool for Bool columns).
    virtual QVariant display(const KutList::Project &p, int row, int column) const = 0;
    /// Edit value: plain text for text-like columns, bool, or option index.
    virtual QVariant edit(const KutList::Project &p, int row, int column) const;
    /// Writes a value; returns false if the value is not valid.
    virtual bool write(KutList::Project &p, int row, int column, const QVariant &value) const = 0;
    virtual KutList::Problem problem(const KutList::Project &p, int row) const;
    virtual QString warning(const KutList::Project &p, int row) const;
    virtual void insertDefault(KutList::Project &p, int at) const = 0;
    virtual void removeAt(KutList::Project &p, int row) const = 0;
    virtual void duplicateAt(KutList::Project &p, int row) const = 0;
    virtual void swapAt(KutList::Project &, int) const
    {
    }
    virtual int partIndex(int) const
    {
        return -1;
    }

    /// Helpers for the subclasses.
    bool writeLength(KutList::Length &target, const QVariant &value, bool allowZero = false) const;
    /// Writes an optional thickness; empty or equal to the material thickness stores 0.
    bool writeThickness(KutList::Length &target, const QVariant &value, const KutList::Material *material) const;
    static bool writeInt(int &target, const QVariant &value, int minimum);
    QVariant optionsFor(int column) const;

    ProjectController *m_controller;
};

class PartsModel : public ProjectTableModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by ProjectController")
public:
    enum Column {
        Enabled,
        Name,
        Length,
        Width,
        Quantity,
        Material,
        Thickness,
        Grain,
        Edges,
        CutSize,
        // Hidden columns: shown as the Edges icon, kept for bulk edit and copy/paste.
        EdgeL1,
        EdgeL2,
        EdgeW1,
        EdgeW2,
        Subtract,
        ColumnCount,
    };
    using ProjectTableModel::ProjectTableModel;
    int columnCount(const QModelIndex &parent = {}) const override;
    bool canSwapDimensions() const override
    {
        return true;
    }
    QString itemName() const override;
    bool columnHidden(int column) const override
    {
        return column >= EdgeL1;
    }

    /// Edge settings of a row for the edge dialog:
    /// {edges: [option index for L1, L2, W1, W2], subtract: bool, length: text, width: text}.
    Q_INVOKABLE QVariantMap edgeSettings(int row) const;
    /// Sets the edges of several rows in one undo step. An option index of -1
    /// keeps the side unchanged; subtract -1 keeps, 0 clears, 1 sets the flag.
    Q_INVOKABLE void setEdgeSettings(const QList<int> &rows, const QVariantList &edges, int subtract);
    /// Switches the grain direction to the next value (none, along length, along width).
    Q_INVOKABLE void cycleGrain(int row);

protected:
    int count(const KutList::Project &p) const override;
    Kind kind(int column) const override;
    QString header(int column) const override;
    int widthHint(int column) const override;
    QVariant display(const KutList::Project &p, int row, int column) const override;
    bool write(KutList::Project &p, int row, int column, const QVariant &value) const override;
    KutList::Problem problem(const KutList::Project &p, int row) const override;
    QString warning(const KutList::Project &p, int row) const override;
    void insertDefault(KutList::Project &p, int at) const override;
    void removeAt(KutList::Project &p, int row) const override;
    void duplicateAt(KutList::Project &p, int row) const override;
    void swapAt(KutList::Project &p, int row) const override;
    int partIndex(int row) const override
    {
        return row;
    }
};

class SheetsModel : public ProjectTableModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by ProjectController")
public:
    enum Column {
        Enabled,
        Name,
        Length,
        Width,
        Quantity,
        Material,
        Thickness,
        Grain,
        Priority,
        ColumnCount,
    };
    using ProjectTableModel::ProjectTableModel;
    int columnCount(const QModelIndex &parent = {}) const override;
    bool canSwapDimensions() const override
    {
        return true;
    }
    QString itemName() const override;

protected:
    int count(const KutList::Project &p) const override;
    Kind kind(int column) const override;
    QString header(int column) const override;
    int widthHint(int column) const override;
    QVariant display(const KutList::Project &p, int row, int column) const override;
    QVariant edit(const KutList::Project &p, int row, int column) const override;
    bool write(KutList::Project &p, int row, int column, const QVariant &value) const override;
    KutList::Problem problem(const KutList::Project &p, int row) const override;
    void insertDefault(KutList::Project &p, int at) const override;
    void removeAt(KutList::Project &p, int row) const override;
    void duplicateAt(KutList::Project &p, int row) const override;
    void swapAt(KutList::Project &p, int row) const override;
};

class EdgeBandsModel : public ProjectTableModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by ProjectController")
public:
    enum Column {
        Name,
        Thickness,
        Allowance,
        Height,
        Color,
        Price,
        ColumnCount,
    };
    using ProjectTableModel::ProjectTableModel;
    int columnCount(const QModelIndex &parent = {}) const override;
    QString itemName() const override;

protected:
    int count(const KutList::Project &p) const override;
    Kind kind(int column) const override;
    QString header(int column) const override;
    int widthHint(int column) const override;
    QVariant display(const KutList::Project &p, int row, int column) const override;
    bool write(KutList::Project &p, int row, int column, const QVariant &value) const override;
    void insertDefault(KutList::Project &p, int at) const override;
    void removeAt(KutList::Project &p, int row) const override;
    void duplicateAt(KutList::Project &p, int row) const override;
};

class MaterialsModel : public ProjectTableModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by ProjectController")
public:
    enum Column {
        Name,
        Thickness,
        Price,
        ColumnCount,
    };
    using ProjectTableModel::ProjectTableModel;
    int columnCount(const QModelIndex &parent = {}) const override;
    QString itemName() const override;

protected:
    int count(const KutList::Project &p) const override;
    Kind kind(int column) const override;
    QString header(int column) const override;
    int widthHint(int column) const override;
    QVariant display(const KutList::Project &p, int row, int column) const override;
    bool write(KutList::Project &p, int row, int column, const QVariant &value) const override;
    void insertDefault(KutList::Project &p, int at) const override;
    void removeAt(KutList::Project &p, int row) const override;
    void duplicateAt(KutList::Project &p, int row) const override;
};

/// Pieces for linear (1D) cutting.
class LinearPartsModel : public ProjectTableModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by ProjectController")
public:
    enum Column {
        Enabled,
        Name,
        Length,
        Quantity,
        Material,
        ColumnCount,
    };
    using ProjectTableModel::ProjectTableModel;
    int columnCount(const QModelIndex &parent = {}) const override;
    QString itemName() const override;

protected:
    int count(const KutList::Project &p) const override;
    Kind kind(int column) const override;
    QString header(int column) const override;
    int widthHint(int column) const override;
    QVariant display(const KutList::Project &p, int row, int column) const override;
    bool write(KutList::Project &p, int row, int column, const QVariant &value) const override;
    KutList::Problem problem(const KutList::Project &p, int row) const override;
    QString warning(const KutList::Project &p, int row) const override;
    void insertDefault(KutList::Project &p, int at) const override;
    void removeAt(KutList::Project &p, int row) const override;
    void duplicateAt(KutList::Project &p, int row) const override;
};

/// Bars, battens and beams in stock for linear cutting.
class LinearStockModel : public ProjectTableModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by ProjectController")
public:
    enum Column {
        Enabled,
        Name,
        Length,
        Quantity,
        Material,
        Priority,
        Price,
        ColumnCount,
    };
    using ProjectTableModel::ProjectTableModel;
    int columnCount(const QModelIndex &parent = {}) const override;
    QString itemName() const override;

protected:
    int count(const KutList::Project &p) const override;
    Kind kind(int column) const override;
    QString header(int column) const override;
    int widthHint(int column) const override;
    QVariant display(const KutList::Project &p, int row, int column) const override;
    QVariant edit(const KutList::Project &p, int row, int column) const override;
    bool write(KutList::Project &p, int row, int column, const QVariant &value) const override;
    KutList::Problem problem(const KutList::Project &p, int row) const override;
    void insertDefault(KutList::Project &p, int at) const override;
    void removeAt(KutList::Project &p, int row) const override;
    void duplicateAt(KutList::Project &p, int row) const override;
};
