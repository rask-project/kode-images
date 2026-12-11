#pragma once

#include "SvgSource.h"

// An SVG made smaller without changing what it draws.
namespace svg
{

struct Optimizing {
    // Places kept after the point; -1: numbers left alone.
    qint32 decimals{3};
    bool comments{true};
    bool editorData{true};
    bool emptyGroups{true};
    bool unusedDefinitions{true};
    bool colors{true};
};

// `text` optimized; the text itself when it cannot be read.
[[nodiscard]] QString optimized(const QString &text, const Optimizing &how);

} // namespace svg
