#pragma once

#include <algorithm>
#include <array>

// Pure column-width policy for the server table: given the widths the user
// chose (or the defaults), which columns are visible, and the viewport width,
// decide the widths actually shown. Kept free of widgets so the clamping and
// distribution rules unit-test without a window.
//
// The rules, in order of importance:
// - The Result column is protected: it is capped at ResultMaximumWidth and
//   shrinks last, so a manually widened column or a restored oversized width
//   can never push it out of the viewport.
// - When the preferred widths overflow the viewport, Address gives up width
//   first, then Alias, then the narrow marker/Type columns. A column the user
//   is actively dragging (honoredColumn) gives up width only after the
//   others, and is itself capped so the rest still fit at their floors.
// - Spare width first goes to Alias (the name the user scans by); beyond
//   AliasFirstExtraWidth it is shared proportionally between Alias, Address
//   and Result (Result only up to its cap), so a wide window does not turn
//   into one very wide name column or one very wide result column.
// - There is no horizontal scrollbar to fall back on (compact is reserved
//   for a future phone layout, where sideways scrolling is not an answer):
//   if even the minimum widths overflow, columns shrink below them to the
//   compact floors -- Address and Alias first, eliding their text, Result
//   last and only to a floor that keeps a figure like "120 ms" readable --
//   and past the floors they keep shrinking in the same order, so the
//   visible total always equals the viewport and never overflows it.
namespace ServerTableColumnLayoutPolicy {

constexpr int DefaultColumn = 0;
constexpr int TypeColumn = 1;
constexpr int AliasColumn = 2;
constexpr int AddressColumn = 3;
constexpr int ResultColumn = 4;
constexpr int ColumnCount = 5;

constexpr int ResultMaximumWidth = 140;
constexpr int AliasFirstExtraWidth = 200;
constexpr int MediumMinimumWidth = 520;
constexpr int MediumMaximumWidth = 900;

inline bool isMediumWidth(int windowWidth)
{
    return windowWidth >= MediumMinimumWidth && windowWidth <= MediumMaximumWidth;
}

inline std::array<int, ColumnCount> minimumWidths()
{
    return {36, 64, 120, 110, 84};
}

// The narrowest a column may be squeezed when the minimums themselves do
// not fit: Alias/Address elide to a stub, Result keeps enough for its
// figure, and the marker/Type columns keep their glyph/short label.
inline std::array<int, ColumnCount> compactFloorWidths()
{
    return {28, 48, 64, 64, 76};
}

inline std::array<int, ColumnCount> maximumWidths()
{
    // Alias is unbounded here; the viewport clamp below is its real cap.
    return {72, 140, 100000, 420, ResultMaximumWidth};
}

inline std::array<int, ColumnCount> fallbackWidths()
{
    return {44, 84, 220, 210, 96};
}

inline int clampPreferredWidth(int column, int width)
{
    if (column < 0 || column >= ColumnCount) {
        return width;
    }
    const int effective = width > 0 ? width : fallbackWidths().at(column);
    return std::clamp(effective, minimumWidths().at(column), maximumWidths().at(column));
}

inline std::array<int, ColumnCount> fitColumnWidths(
    const std::array<int, ColumnCount>& preferredWidths,
    const std::array<bool, ColumnCount>& visibleColumns,
    int viewportWidth,
    int honoredColumn = -1)
{
    std::array<int, ColumnCount> widths{};
    for (int column = 0; column < ColumnCount; ++column) {
        widths.at(column) = clampPreferredWidth(column, preferredWidths.at(column));
    }
    if (viewportWidth <= 0) {
        return widths;
    }

    const auto visibleTotal = [&widths, &visibleColumns]() {
        int total = 0;
        for (int column = 0; column < ColumnCount; ++column) {
            if (visibleColumns.at(column)) {
                total += widths.at(column);
            }
        }
        return total;
    };

    const int total = visibleTotal();
    if (total < viewportWidth) {
        int extra = viewportWidth - total;
        const auto grow = [&widths, &visibleColumns, &extra](int column, int amount) {
            if (amount <= 0 || extra <= 0 || !visibleColumns.at(column)) {
                return 0;
            }
            const int room = maximumWidths().at(column) - widths.at(column);
            const int grown = std::min({amount, extra, std::max(0, room)});
            widths.at(column) += grown;
            extra -= grown;
            return grown;
        };

        // The first slice of spare width is all Alias, which preserves the
        // familiar layout around the normal window width; only genuinely
        // wide windows share the rest proportionally.
        grow(AliasColumn, std::min(extra, AliasFirstExtraWidth));
        if (extra > 0) {
            const int shared = extra;
            grow(AliasColumn, shared * 55 / 100);
            grow(AddressColumn, shared * 35 / 100);
            grow(ResultColumn, shared * 10 / 100);
            // Caps (Result, Address) and rounding leave a remainder; Alias
            // absorbs it, then Address if Alias is hidden.
            grow(AliasColumn, extra);
            grow(AddressColumn, extra);
            grow(ResultColumn, extra);
        }
        return widths;
    }

    int deficit = total - viewportWidth;
    std::array<int, ColumnCount> shrinkOrder{};
    if (honoredColumn >= 0 && honoredColumn < ColumnCount && honoredColumn != ResultColumn) {
        // The column being dragged keeps its width while the flexible
        // columns around it yield; it yields only once they are at their
        // minimums, which caps a drag so Result stays in view.
        int position = 0;
        for (int column : {AliasColumn, AddressColumn, TypeColumn, DefaultColumn}) {
            if (column != honoredColumn) {
                shrinkOrder.at(position++) = column;
            }
        }
        shrinkOrder.at(position++) = honoredColumn;
        shrinkOrder.at(position) = ResultColumn;
    } else {
        shrinkOrder = {AddressColumn, AliasColumn, TypeColumn, DefaultColumn, ResultColumn};
    }

    const auto shrinkTo = [&widths, &visibleColumns, &deficit, &shrinkOrder](
                              const std::array<int, ColumnCount>& floors) {
        for (int column : shrinkOrder) {
            if (deficit <= 0) {
                break;
            }
            if (!visibleColumns.at(column)) {
                continue;
            }
            const int shrinkable = widths.at(column) - floors.at(column);
            const int shrunk = std::min(deficit, std::max(0, shrinkable));
            widths.at(column) -= shrunk;
            deficit -= shrunk;
        }
    };
    // First to the normal minimums, then below them to the compact floors
    // (text elides instead of scrolling sideways), and finally -- only for
    // a viewport narrower than the floors themselves -- toward zero in the
    // same order, so Result is the last thing squeezed and the visible
    // total still lands exactly on the viewport width.
    shrinkTo(minimumWidths());
    shrinkTo(compactFloorWidths());
    shrinkTo(std::array<int, ColumnCount>{0, 0, 0, 0, 0});
    return widths;
}

} // namespace ServerTableColumnLayoutPolicy
