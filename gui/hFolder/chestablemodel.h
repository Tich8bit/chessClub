#ifndef CHESTABLEMODEL_H
#define CHESTABLEMODEL_H

#include <QAbstractTableModel>
#include <QColor>
#include <QIcon>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

class ChessTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum class Roles : int {
        SortRole = Qt::UserRole + 10
    };

    struct Row {
        int id = -1;
        bool muted = false;
        QVector<bool> mutedColumns;
        QVector<QIcon> icons;
        QVector<QColor> foregrounds;
        QVector<QColor> backgrounds;
        QStringList text;
        QVector<QVariant> values;
    };

    explicit ChessTableModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    void resetRows(const QStringList &headers, const QVector<Row> &rows);
    void setHorizontalHeaderIcons(const QVector<QIcon> &icons);
    int idAt(int row) const;

private:
    QStringList _headers;
    QVector<QIcon> _headerIcons;
    QVector<Row> _rows;
};

#endif