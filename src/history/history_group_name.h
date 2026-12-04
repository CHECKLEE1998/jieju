#pragma once

#include <QTextBoundaryFinder>
#include <QValidator>

namespace HistoryGroupName {
constexpr int maximumLength = 8;

inline bool withinLimit(const QString &name)
{
    QTextBoundaryFinder characters(QTextBoundaryFinder::Grapheme, name);
    for (int count = 0; characters.toNextBoundary() >= 0; ++count) {
        if (count == maximumLength) {
            return false;
        }
    }
    return true;
}

class Validator final : public QValidator
{
public:
    explicit Validator(QObject *parent, const QString &original = {})
        : QValidator(parent), m_legacyLength(withinLimit(original) ? 0 : original.size()) {}

    State validate(QString &input, int &) const override
    {
        const auto name = input.trimmed();
        if (name.isEmpty()) {
            return Intermediate;
        }
        if (withinLimit(name)) {
            return Acceptable;
        }
        // 已有长名称允许逐步删除字符，达到限制后才能保存。
        return name.size() <= m_legacyLength ? Intermediate : Invalid;
    }

private:
    const qsizetype m_legacyLength;
};
}

