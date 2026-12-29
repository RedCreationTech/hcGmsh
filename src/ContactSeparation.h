#pragma once

#include <QVariantMap>
#include <functional>

class QTableWidget;
class vtkDataSet;

namespace gmp::detection {

// This inspection only updates the draft table. The model never stores a
// measured distance as the search threshold or the solver tolerance.
void recalculate(QTableWidget *table, int row, vtkDataSet *primary,
                 vtkDataSet *secondary, const QVariantMap &source,
                 std::function<bool()> current,
                 std::function<void(QString)> report);

} // namespace gmp::detection
