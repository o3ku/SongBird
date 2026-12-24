#pragma once

#include <QAbstractListModel>
#include <QFont>
#include <QStringList>
#include <QVector>

#include "common/LogSeverity.h"

class LogListModel final : public QAbstractListModel {
    Q_OBJECT

public:
    enum CustomRole {
        LineCountRole = Qt::UserRole + 1,
        // The line's LogSeverity as an int, so the delegate can colour by
        // level without re-parsing the "[E]" marker out of the text.
        SeverityRole = Qt::UserRole + 2,
    };

    explicit LogListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    void setWrapConfiguration(const QFont& font, int textWidth);
    void appendLine(const QString& line, LogSeverity severity = LogSeverity::Info);
    void clear();
    QStringList lines() const;

private:
    struct LogEntry {
        QString text;
        int visualLineCount = 1;
        LogSeverity severity = LogSeverity::Info;
    };

    static QString normalizeLine(const QString& text);
    int computeVisualLineCount(const QString& text) const;

    QVector<LogEntry> entries_;
    QFont wrapFont_;
    int textWidth_ = 0;
};
